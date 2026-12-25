#include "Physics/Collision/DynamicBVH.h"
#include "Core/Utility/ErrorUtility.h"
#include <algorithm>
#include <cmath>
#include <array>

namespace Irufemi {
namespace {
// AABBのマージン（オブジェクトが少し動いてもRebuildを避けるための「太らせる」余白）
constexpr float kAabbMargin = 0.5f;
} // namespace

DynamicBVH::DynamicBVH() {
    // メモリアロケーションを防ぐための事前確保
    nodes_.reserve(10000);
}

void DynamicBVH::Clear() {
    nodes_.clear();
    rootIndex_ = -1;
    freeListFirst_ = -1;
    reinsertionCount_ = 0;
}

int32_t DynamicBVH::AllocateNode() {
    // フリーリストに空きがあれば再利用
    if (freeListFirst_ != -1) {
        int32_t nodeId = freeListFirst_;
        freeListFirst_ = nodes_[nodeId].parentIndex; // フリーリストの次を指している

        // 初期化
        nodes_[nodeId].parentIndex = -1;
        nodes_[nodeId].leftChildIndex = -1;
        nodes_[nodeId].rightChildIndex = -1;
        nodes_[nodeId].collider = nullptr;
        return nodeId;
    }

    // なければ新規追加
    nodes_.push_back(BVHNode());
    return static_cast<int32_t>(nodes_.size() - 1);
}

void DynamicBVH::FreeNode(int32_t nodeId) {
    if (nodeId < 0 || nodeId >= nodes_.size()) {
        return;
    }

    // nextポインタの代わりにparentIndexを使ってリストを繋ぐ
    nodes_[nodeId].parentIndex = freeListFirst_;
    nodes_[nodeId].leftChildIndex = -1;
    nodes_[nodeId].rightChildIndex = -1;
    nodes_[nodeId].collider = nullptr;
    freeListFirst_ = nodeId;
}

AABB DynamicBVH::MergeAABB(const AABB& a, const AABB& b) const {
    AABB result;
    result.min.x = (std::min)(a.min.x, b.min.x);
    result.min.y = (std::min)(a.min.y, b.min.y);
    result.min.z = (std::min)(a.min.z, b.min.z);

    result.max.x = (std::max)(a.max.x, b.max.x);
    result.max.y = (std::max)(a.max.y, b.max.y);
    result.max.z = (std::max)(a.max.z, b.max.z);
    return result;
}

float DynamicBVH::SurfaceArea(const AABB& aabb) const {
    float dx = aabb.max.x - aabb.min.x;
    float dy = aabb.max.y - aabb.min.y;
    float dz = aabb.max.z - aabb.min.z;
    return 2.0f * (dx * dy + dy * dz + dz * dx);
}

bool DynamicBVH::Intersects(const AABB& a, const AABB& b) const {
    if (a.max.x < b.min.x || a.min.x > b.max.x) {
        return false;
    }
    if (a.max.y < b.min.y || a.min.y > b.max.y) {
        return false;
    }
    if (a.max.z < b.min.z || a.min.z > b.max.z) {
        return false;
    }
    return true;
}

int32_t DynamicBVH::Insert(ColliderComponent* collider, const AABB& aabb) {
    int32_t nodeId = AllocateNode();

    // マージンを持たせて太らせる
    AABB fattenedAABB;
    fattenedAABB.min.x = aabb.min.x - kAabbMargin;
    fattenedAABB.min.y = aabb.min.y - kAabbMargin;
    fattenedAABB.min.z = aabb.min.z - kAabbMargin;
    fattenedAABB.max.x = aabb.max.x + kAabbMargin;
    fattenedAABB.max.y = aabb.max.y + kAabbMargin;
    fattenedAABB.max.z = aabb.max.z + kAabbMargin;

    nodes_[nodeId].aabb = fattenedAABB;
    nodes_[nodeId].collider = collider;

    InsertLeaf(nodeId);
    return nodeId;
}

void DynamicBVH::Remove(int32_t nodeId) {
    if (nodeId < 0 || static_cast<size_t>(nodeId) >= nodes_.size()) {
        return;
    }
    RemoveLeaf(nodeId);
    FreeNode(nodeId);
}

void DynamicBVH::Update(int32_t nodeId, const AABB& newAABB) {
    if (nodeId == -1 || nodeId >= nodes_.size()) {
        return;
    }

    // 現在のFattened AABBが、新しいAABBを完全に包んでいるかチェック
    const AABB& fatAABB = nodes_[nodeId].aabb;
    bool isContained = newAABB.min.x >= fatAABB.min.x && newAABB.max.x <= fatAABB.max.x &&
                       newAABB.min.y >= fatAABB.min.y && newAABB.max.y <= fatAABB.max.y &&
                       newAABB.min.z >= fatAABB.min.z && newAABB.max.z <= fatAABB.max.z;

    if (isContained) {
        // ツリー構造の再構築が不要なため早期リターン
        return;
    }

    // はみ出してしまった場合は一度ツリーから外して再挿入する
    ColliderComponent* collider = nodes_[nodeId].collider;
    RemoveLeaf(nodeId);

    // 新たに太らせる
    AABB fattenedAABB;
    fattenedAABB.min.x = newAABB.min.x - kAabbMargin;
    fattenedAABB.min.y = newAABB.min.y - kAabbMargin;
    fattenedAABB.min.z = newAABB.min.z - kAabbMargin;
    fattenedAABB.max.x = newAABB.max.x + kAabbMargin;
    fattenedAABB.max.y = newAABB.max.y + kAabbMargin;
    fattenedAABB.max.z = newAABB.max.z + kAabbMargin;

    nodes_[nodeId].aabb = fattenedAABB;
    nodes_[nodeId].collider = collider;

    InsertLeaf(nodeId);
    ++reinsertionCount_;
}

void DynamicBVH::InsertLeaf(int32_t leafIndex) {
    if (rootIndex_ == -1) {
        rootIndex_ = leafIndex;
        return;
    }

    // SAH(Surface Area Heuristic)に基づいて最もコストが低いノードを探す
    AABB leafAABB = nodes_[leafIndex].aabb;
    int32_t index = rootIndex_;

    while (!nodes_[index].IsLeaf()) {
        int32_t left = nodes_[index].leftChildIndex;
        int32_t right = nodes_[index].rightChildIndex;

        float area = SurfaceArea(nodes_[index].aabb);

        AABB combinedAABB = MergeAABB(nodes_[index].aabb, leafAABB);
        float combinedArea = SurfaceArea(combinedAABB);

        // 新しい親を作る場合のコスト
        float costCreation = 2.0f * combinedArea;
        // 下に降りる場合のベースコスト
        float costDescent = 2.0f * (combinedArea - area);

        // 左に降りるコスト
        float costLeft;
        AABB aabbLeft = MergeAABB(leafAABB, nodes_[left].aabb);
        if (nodes_[left].IsLeaf()) {
            costLeft = costDescent + SurfaceArea(aabbLeft);
        } else {
            float oldArea = SurfaceArea(nodes_[left].aabb);
            float newArea = SurfaceArea(aabbLeft);
            costLeft = costDescent + (newArea - oldArea);
        }

        // 右に降りるコスト
        float costRight;
        AABB aabbRight = MergeAABB(leafAABB, nodes_[right].aabb);
        if (nodes_[right].IsLeaf()) {
            costRight = costDescent + SurfaceArea(aabbRight);
        } else {
            float oldArea = SurfaceArea(nodes_[right].aabb);
            float newArea = SurfaceArea(aabbRight);
            costRight = costDescent + (newArea - oldArea);
        }

        // どこが一番安いか
        if (costCreation < costLeft && costCreation < costRight) {
            break;
        }

        if (costLeft < costRight) {
            index = left;
        } else {
            index = right;
        }
    }

    int32_t sibling = index;
    int32_t oldParent = nodes_[sibling].parentIndex;
    int32_t newParent = AllocateNode();

    nodes_[newParent].parentIndex = oldParent;
    nodes_[newParent].aabb = MergeAABB(leafAABB, nodes_[sibling].aabb);
    nodes_[newParent].leftChildIndex = sibling;
    nodes_[newParent].rightChildIndex = leafIndex;
    nodes_[newParent].collider = nullptr;

    nodes_[sibling].parentIndex = newParent;
    nodes_[leafIndex].parentIndex = newParent;

    if (oldParent != -1) {
        if (nodes_[oldParent].leftChildIndex == sibling) {
            nodes_[oldParent].leftChildIndex = newParent;
        } else {
            nodes_[oldParent].rightChildIndex = newParent;
        }
    } else {
        rootIndex_ = newParent;
    }

    Refit(nodes_[leafIndex].parentIndex);
}

void DynamicBVH::RemoveLeaf(int32_t leafIndex) {
    if (leafIndex < 0 || static_cast<size_t>(leafIndex) >= nodes_.size()) {
        return;
    }
    if (leafIndex == rootIndex_) {
        rootIndex_ = -1;
        return;
    }

    int32_t parent = nodes_[leafIndex].parentIndex;
    if (parent < 0 || static_cast<size_t>(parent) >= nodes_.size()) {
        return; // 二重削除や未挿入ノードからの範囲外アクセスを防止
    }
    int32_t grandParent = nodes_[parent].parentIndex;
    int32_t sibling =
        (nodes_[parent].leftChildIndex == leafIndex) ? nodes_[parent].rightChildIndex : nodes_[parent].leftChildIndex;

    if (grandParent != -1) {
        if (nodes_[grandParent].leftChildIndex == parent) {
            nodes_[grandParent].leftChildIndex = sibling;
        } else {
            nodes_[grandParent].rightChildIndex = sibling;
        }
        nodes_[sibling].parentIndex = grandParent;
        FreeNode(parent);
        Refit(grandParent);
    } else {
        rootIndex_ = sibling;
        nodes_[sibling].parentIndex = -1;
        FreeNode(parent);
    }
}

void DynamicBVH::Refit(int32_t nodeIndex) {
    while (nodeIndex != -1) {
        int32_t left = nodes_[nodeIndex].leftChildIndex;
        int32_t right = nodes_[nodeIndex].rightChildIndex;

        nodes_[nodeIndex].aabb = MergeAABB(nodes_[left].aabb, nodes_[right].aabb);
        nodeIndex = nodes_[nodeIndex].parentIndex;
    }
}

void DynamicBVH::GetPotentialCollisionPairs(
    std::vector<std::pair<ColliderComponent*, ColliderComponent*>>& outPairs) const {
    outPairs.clear();
    if (rootIndex_ != -1) {
        ComputeSelfPairs(rootIndex_, outPairs);
    }
}

void DynamicBVH::ComputeSelfPairs(int32_t nodeIndex,
                                  std::vector<std::pair<ColliderComponent*, ColliderComponent*>>& outPairs) const {
    if (nodeIndex == -1 || nodes_[nodeIndex].IsLeaf()) {
        return;
    }

    int32_t left = nodes_[nodeIndex].leftChildIndex;
    int32_t right = nodes_[nodeIndex].rightChildIndex;

    ComputePairs(left, right, outPairs);
    ComputeSelfPairs(left, outPairs);
    ComputeSelfPairs(right, outPairs);
}

void DynamicBVH::ComputePairs(int32_t node0, int32_t node1,
                              std::vector<std::pair<ColliderComponent*, ColliderComponent*>>& outPairs) const {
    if (node0 == -1 || node1 == -1) {
        return;
    }

    if (!Intersects(nodes_[node0].aabb, nodes_[node1].aabb)) {
        return;
    }

    bool isLeaf0 = nodes_[node0].IsLeaf();
    bool isLeaf1 = nodes_[node1].IsLeaf();

    if (isLeaf0 && isLeaf1) {
        outPairs.push_back({nodes_[node0].collider, nodes_[node1].collider});
    } else if (isLeaf0) {
        ComputePairs(node0, nodes_[node1].leftChildIndex, outPairs);
        ComputePairs(node0, nodes_[node1].rightChildIndex, outPairs);
    } else if (isLeaf1) {
        ComputePairs(nodes_[node0].leftChildIndex, node1, outPairs);
        ComputePairs(nodes_[node0].rightChildIndex, node1, outPairs);
    } else {
        float area0 = SurfaceArea(nodes_[node0].aabb);
        float area1 = SurfaceArea(nodes_[node1].aabb);

        if (area0 > area1) {
            ComputePairs(nodes_[node0].leftChildIndex, node1, outPairs);
            ComputePairs(nodes_[node0].rightChildIndex, node1, outPairs);
        } else {
            ComputePairs(node0, nodes_[node1].leftChildIndex, outPairs);
            ComputePairs(node0, nodes_[node1].rightChildIndex, outPairs);
        }
    }
}

void DynamicBVH::Query(const AABB& testAabb, std::vector<ColliderComponent*>& outColliders) const {
    if (rootIndex_ == -1) {
        return;
    }

    std::array<int32_t, 256> stack;
    int32_t stackCount = 0;
    stack[stackCount++] = rootIndex_;

    while (stackCount > 0) {
        int32_t index = stack[--stackCount];

        if (Intersects(nodes_[index].aabb, testAabb)) {
            if (nodes_[index].IsLeaf()) {
                if (nodes_[index].collider) {
                    outColliders.push_back(nodes_[index].collider);
                }
            } else {
                if (stackCount + 2 <= static_cast<int32_t>(stack.size())) {
                    stack[stackCount++] = nodes_[index].leftChildIndex;
                    stack[stackCount++] = nodes_[index].rightChildIndex;
                } else {
                    IRUFEMI_ASSERT_MSG(false, "DynamicBVH::Query: traversal stack overflow (depth > 256).");
                }
            }
        }
    }
}

void DynamicBVH::RaycastQuery(const Ray& ray, float maxDistance, std::vector<ColliderComponent*>& outHits) const {
    if (rootIndex_ == -1) {
        return;
    }

    std::array<int32_t, 256> stack;
    int32_t stackCount = 0;
    stack[stackCount++] = rootIndex_;

    while (stackCount > 0) {
        int32_t index = stack[--stackCount];

        // ノードのAABBとRayが maxDistance 以内で交差するか枝刈り判定
        float hitDist = 0.0f;
        if (Collision::IsCollision(ray, nodes_[index].aabb, hitDist) && hitDist <= maxDistance) {

            if (nodes_[index].IsLeaf()) {
                if (nodes_[index].collider) {
                    outHits.push_back(nodes_[index].collider);
                }
            } else {
                if (stackCount + 2 <= static_cast<int32_t>(stack.size())) {
                    stack[stackCount++] = nodes_[index].leftChildIndex;
                    stack[stackCount++] = nodes_[index].rightChildIndex;
                } else {
                    IRUFEMI_ASSERT_MSG(false, "DynamicBVH::RaycastQuery: traversal stack overflow (depth > 256).");
                }
            }
        }
    }
}

void DynamicBVH::Rebuild() {
    if (rootIndex_ == -1 || nodes_[rootIndex_].IsLeaf()) {
        reinsertionCount_ = 0;
        return;
    }

    // 偏ったツリーでも取りこぼさないよう可変長スタックで全ノードを走査し、
    // 葉ノード（ID不変）と解放対象の内部ノードを分離収集する
    std::vector<int32_t> traversalStack;
    std::vector<LeafEntry> leaves;
    std::vector<int32_t> internalNodes;
    traversalStack.reserve(256);
    leaves.reserve(nodes_.size() / 2 + 1);
    internalNodes.reserve(nodes_.size() / 2 + 1);

    traversalStack.push_back(rootIndex_);
    while (!traversalStack.empty()) {
        const int32_t idx = traversalStack.back();
        traversalStack.pop_back();
        if (idx < 0 || static_cast<size_t>(idx) >= nodes_.size()) {
            continue;
        }

        const BVHNode& node = nodes_[idx];
        if (node.IsLeaf()) {
            LeafEntry entry{};
            entry.nodeId = idx;
            entry.center.x = (node.aabb.min.x + node.aabb.max.x) * 0.5f;
            entry.center.y = (node.aabb.min.y + node.aabb.max.y) * 0.5f;
            entry.center.z = (node.aabb.min.z + node.aabb.max.z) * 0.5f;
            leaves.push_back(entry);
        } else {
            internalNodes.push_back(idx);
            if (node.leftChildIndex != -1) {
                traversalStack.push_back(node.leftChildIndex);
            }
            if (node.rightChildIndex != -1) {
                traversalStack.push_back(node.rightChildIndex);
            }
        }
    }

    // 既存の内部ノードのみをフリーリストへ返却（BuildSubtree で同数がゼロアロケーション再利用される）
    for (int32_t internalId : internalNodes) {
        FreeNode(internalId);
    }

    if (leaves.empty()) {
        rootIndex_ = -1;
        reinsertionCount_ = 0;
        return;
    }

    rootIndex_ = BuildSubtree(leaves.data(), leaves.size(), -1);
    reinsertionCount_ = 0;
}

int32_t DynamicBVH::BuildSubtree(LeafEntry* entries, size_t count, int32_t parentIndex) {
    if (count == 1) {
        const int32_t leafId = entries[0].nodeId;
        nodes_[leafId].parentIndex = parentIndex;
        nodes_[leafId].leftChildIndex = -1;
        nodes_[leafId].rightChildIndex = -1;
        return leafId;
    }

    // 葉の中心点群の広がりが最も大きい軸を選択
    Vector3 minCenter = entries[0].center;
    Vector3 maxCenter = entries[0].center;
    for (size_t i = 1; i < count; ++i) {
        minCenter.x = (std::min)(minCenter.x, entries[i].center.x);
        minCenter.y = (std::min)(minCenter.y, entries[i].center.y);
        minCenter.z = (std::min)(minCenter.z, entries[i].center.z);
        maxCenter.x = (std::max)(maxCenter.x, entries[i].center.x);
        maxCenter.y = (std::max)(maxCenter.y, entries[i].center.y);
        maxCenter.z = (std::max)(maxCenter.z, entries[i].center.z);
    }

    const float extentX = maxCenter.x - minCenter.x;
    const float extentY = maxCenter.y - minCenter.y;
    const float extentZ = maxCenter.z - minCenter.z;

    int axis = 0;
    if (extentY > extentX && extentY >= extentZ) {
        axis = 1;
    } else if (extentZ > extentX && extentZ > extentY) {
        axis = 2;
    }

    const size_t mid = count / 2;
    std::nth_element(entries, entries + mid, entries + count, [axis](const LeafEntry& a, const LeafEntry& b) {
        if (axis == 0) {
            return a.center.x < b.center.x;
        }
        if (axis == 1) {
            return a.center.y < b.center.y;
        }
        return a.center.z < b.center.z;
    });

    const int32_t internalId = AllocateNode();
    const int32_t leftId = BuildSubtree(entries, mid, internalId);
    const int32_t rightId = BuildSubtree(entries + mid, count - mid, internalId);

    nodes_[internalId].parentIndex = parentIndex;
    nodes_[internalId].leftChildIndex = leftId;
    nodes_[internalId].rightChildIndex = rightId;
    nodes_[internalId].collider = nullptr;
    nodes_[internalId].aabb = MergeAABB(nodes_[leftId].aabb, nodes_[rightId].aabb);
    return internalId;
}

int32_t DynamicBVH::GetHeight() const {
    if (rootIndex_ == -1) {
        return 0;
    }

    int32_t maxHeight = 0;
    std::vector<std::pair<int32_t, int32_t>> stack;
    stack.reserve(128);
    stack.push_back({rootIndex_, 1});

    while (!stack.empty()) {
        const auto [idx, depth] = stack.back();
        stack.pop_back();
        if (idx < 0 || static_cast<size_t>(idx) >= nodes_.size()) {
            continue;
        }

        maxHeight = (std::max)(maxHeight, depth);
        const BVHNode& node = nodes_[idx];
        if (!node.IsLeaf()) {
            if (node.leftChildIndex != -1) {
                stack.push_back({node.leftChildIndex, depth + 1});
            }
            if (node.rightChildIndex != -1) {
                stack.push_back({node.rightChildIndex, depth + 1});
            }
        }
    }
    return maxHeight;
}

float DynamicBVH::GetTotalSurfaceArea() const {
    if (rootIndex_ == -1) {
        return 0.0f;
    }

    float totalArea = 0.0f;
    std::vector<int32_t> stack;
    stack.reserve(128);
    stack.push_back(rootIndex_);

    while (!stack.empty()) {
        const int32_t idx = stack.back();
        stack.pop_back();
        if (idx < 0 || static_cast<size_t>(idx) >= nodes_.size()) {
            continue;
        }

        const BVHNode& node = nodes_[idx];
        if (!node.IsLeaf()) {
            totalArea += SurfaceArea(node.aabb);
            if (node.leftChildIndex != -1) {
                stack.push_back(node.leftChildIndex);
            }
            if (node.rightChildIndex != -1) {
                stack.push_back(node.rightChildIndex);
            }
        }
    }
    return totalArea;
}

} // namespace Irufemi
