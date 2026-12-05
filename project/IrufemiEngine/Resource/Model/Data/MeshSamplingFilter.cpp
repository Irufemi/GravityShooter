#include "Resource/Model/Data/MeshSamplingFilter.h"
#include "Core/Utility/ErrorUtility.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Resource/Model/Data/ObjModel.h"
#include "Resource/Model/Data/SkeletonData.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <queue>

namespace Irufemi {

namespace {

constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;

void HashBytes(uint64_t& h, const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        h ^= static_cast<uint64_t>(bytes[i]);
        h *= kFnvPrime;
    }
}

void HashFloat(uint64_t& h, float v) {
    // -0.0f を +0.0f へ正規化してハッシュ不一致を防ぐ
    if (v == 0.0f) {
        v = 0.0f;
    }
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    HashBytes(h, &bits, sizeof(bits));
}

void HashBool(uint64_t& h, bool v) {
    uint8_t b = v ? 1 : 0;
    HashBytes(h, &b, sizeof(b));
}

void HashVec3(uint64_t& h, const Vector3& v) {
    HashFloat(h, v.x);
    HashFloat(h, v.y);
    HashFloat(h, v.z);
}

bool FloatNear(float a, float b) {
    return std::fabs(a - b) <= 1e-6f;
}

bool Vec3Near(const Vector3& a, const Vector3& b) {
    return FloatNear(a.x, b.x) && FloatNear(a.y, b.y) && FloatNear(a.z, b.z);
}

} // namespace

uint64_t MeshSamplingFilter::ComputeHash() const {
    uint64_t h = kFnvOffsetBasis;

    // ボーン順序の差異でキャッシュミスしないようソートコピーでハッシュ化
    std::vector<std::string> sortedBones = boneNames;
    std::sort(sortedBones.begin(), sortedBones.end());
    size_t count = sortedBones.size();
    HashBytes(h, &count, sizeof(count));
    for (const auto& name : sortedBones) {
        size_t len = name.size();
        HashBytes(h, &len, sizeof(len));
        if (len > 0) {
            HashBytes(h, name.data(), len);
        }
    }

    HashBool(h, includeChildBones);
    HashFloat(h, minBoneWeight);

    HashBool(h, useNormalFilter);
    HashVec3(h, normalDirection);
    HashFloat(h, minNormalDot);

    HashBool(h, useBoundsFilter);
    HashVec3(h, boundsMin);
    HashVec3(h, boundsMax);

    return h;
}

bool MeshSamplingFilter::operator==(const MeshSamplingFilter& other) const {
    return boneNames == other.boneNames && includeChildBones == other.includeChildBones &&
           FloatNear(minBoneWeight, other.minBoneWeight) && useNormalFilter == other.useNormalFilter &&
           Vec3Near(normalDirection, other.normalDirection) && FloatNear(minNormalDot, other.minNormalDot) &&
           useBoundsFilter == other.useBoundsFilter && Vec3Near(boundsMin, other.boundsMin) &&
           Vec3Near(boundsMax, other.boundsMax);
}

std::vector<uint32_t> BuildMeshSamplingIndices(const ObjModel& model, const SkeletonData* skeleton,
                                               const MeshSamplingFilter& filter,
                                               uint32_t* outTotalVertices) {
    uint32_t totalVertices = 0;
    for (const auto& mesh : model.meshes) {
        totalVertices += static_cast<uint32_t>(mesh.vertices.size());
    }
    if (outTotalVertices) {
        *outTotalVertices = totalVertices;
    }
    if (totalVertices == 0) {
        return {};
    }

    // 1. ボーンフィルタ評価用の頂点別ウェイト合算配列
    const bool evaluateBones = !filter.boneNames.empty();
    std::vector<float> vertexBoneWeights;
    if (evaluateBones) {
        vertexBoneWeights.assign(totalVertices, 0.0f);
        if (skeleton && !skeleton->joints.empty() && !model.skinClusterData.empty()) {
            std::vector<uint8_t> allowedJoints(skeleton->joints.size(), 0);
            std::queue<int32_t> bfs;
            for (const auto& boneName : filter.boneNames) {
                auto it = skeleton->jointMap.find(boneName);
                if (it != skeleton->jointMap.end()) {
                    int32_t idx = it->second;
                    if (idx >= 0 && static_cast<size_t>(idx) < allowedJoints.size() && !allowedJoints[idx]) {
                        allowedJoints[idx] = 1;
                        if (filter.includeChildBones) {
                            bfs.push(idx);
                        }
                    }
                }
            }
            while (!bfs.empty()) {
                int32_t cur = bfs.front();
                bfs.pop();
                for (int32_t childIdx : skeleton->joints[cur].children) {
                    if (childIdx >= 0 && static_cast<size_t>(childIdx) < allowedJoints.size() &&
                        !allowedJoints[childIdx]) {
                        allowedJoints[childIdx] = 1;
                        bfs.push(childIdx);
                    }
                }
            }

            for (const auto& [jointName, jointWeightData] : model.skinClusterData) {
                auto it = skeleton->jointMap.find(jointName);
                if (it == skeleton->jointMap.end()) {
                    continue;
                }
                int32_t jIdx = it->second;
                if (jIdx < 0 || static_cast<size_t>(jIdx) >= allowedJoints.size() || !allowedJoints[jIdx]) {
                    continue;
                }
                for (const auto& vw : jointWeightData.vertexWeights) {
                    if (vw.vertexIndex < totalVertices) {
                        vertexBoneWeights[vw.vertexIndex] += vw.weight;
                    }
                }
            }
        }
    }

    // 2. 法線フィルタ基準ベクトルの正規化
    Vector3 normDir = filter.normalDirection;
    float normDirLen = std::sqrt(normDir.x * normDir.x + normDir.y * normDir.y + normDir.z * normDir.z);
    if (normDirLen > 1e-5f) {
        normDir.x /= normDirLen;
        normDir.y /= normDirLen;
        normDir.z /= normDirLen;
    } else {
        normDir = {0.0f, 0.0f, -1.0f};
    }

    // 3. ローカル範囲の Min/Max 正規化（逆転入力にも安全対応）
    Vector3 bMin = {(std::min)(filter.boundsMin.x, filter.boundsMax.x),
                    (std::min)(filter.boundsMin.y, filter.boundsMax.y),
                    (std::min)(filter.boundsMin.z, filter.boundsMax.z)};
    Vector3 bMax = {(std::max)(filter.boundsMin.x, filter.boundsMax.x),
                    (std::max)(filter.boundsMin.y, filter.boundsMax.y),
                    (std::max)(filter.boundsMin.z, filter.boundsMax.z)};

    // 4. 全サブメッシュ連結頂点のフィルタリング走査
    std::vector<uint32_t> matchedIndices;
    matchedIndices.reserve(totalVertices / 2);

    uint32_t globalIdx = 0;
    for (const auto& mesh : model.meshes) {
        for (const auto& v : mesh.vertices) {
            bool passed = true;

            if (evaluateBones) {
                if (vertexBoneWeights[globalIdx] < filter.minBoneWeight) {
                    passed = false;
                }
            }

            if (passed && filter.useNormalFilter) {
                float nLen = std::sqrt(v.normal.x * v.normal.x + v.normal.y * v.normal.y + v.normal.z * v.normal.z);
                if (nLen > 1e-5f) {
                    float dotVal = (v.normal.x * normDir.x + v.normal.y * normDir.y + v.normal.z * normDir.z) / nLen;
                    if (dotVal < filter.minNormalDot) {
                        passed = false;
                    }
                } else {
                    passed = false;
                }
            }

            if (passed && filter.useBoundsFilter) {
                if (v.position.x < bMin.x || v.position.x > bMax.x || v.position.y < bMin.y || v.position.y > bMax.y ||
                    v.position.z < bMin.z || v.position.z > bMax.z) {
                    passed = false;
                }
            }

            if (passed) {
                matchedIndices.push_back(globalIdx);
            }
            ++globalIdx;
        }
    }

    return matchedIndices;
}

std::shared_ptr<MeshSamplingRegion> CreateMeshSamplingRegion(DirectXCommon* dxCommon, const ObjModel& model,
                                                             const SkeletonData* skeleton,
                                                             const MeshSamplingFilter& filter) {
    auto region = std::make_shared<MeshSamplingRegion>();
    region->isFiltered = !filter.IsEmpty();

    uint32_t totalVertices = 0;
    std::vector<uint32_t> indices = BuildMeshSamplingIndices(model, skeleton, filter, &totalVertices);

    region->totalVertexCount = totalVertices;
    region->sampleCount = static_cast<uint32_t>(indices.size());

    // フィルタ未指定ならインデックスバッファ生成を省き全頂点直接参照で最適化
    if (!region->isFiltered) {
        return region;
    }

    if (dxCommon && !indices.empty()) {
        const size_t byteSize = sizeof(uint32_t) * indices.size();
        region->indexBuffer = dxCommon->CreateBufferResource(byteSize);
        if (region->indexBuffer) {
            uint32_t* mapped = nullptr;
            HRESULT hr = region->indexBuffer->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
            if (IRUFEMI_CHECK_HR(hr, "CreateMeshSamplingRegion: Failed to map index buffer.") && mapped) {
                std::memcpy(mapped, indices.data(), byteSize);
                region->indexBuffer->Unmap(0, nullptr);
                region->gpuVirtualAddress = region->indexBuffer->GetGPUVirtualAddress();
            }
        }
    }

    return region;
}

Microsoft::WRL::ComPtr<ID3D12Resource> CreateCombinedBindPoseVertexBuffer(DirectXCommon* dxCommon,
                                                                          const ObjModel& model,
                                                                          uint32_t& outTotalVertices) {
    outTotalVertices = 0;
    for (const auto& mesh : model.meshes) {
        outTotalVertices += static_cast<uint32_t>(mesh.vertices.size());
    }
    if (!dxCommon || outTotalVertices == 0) {
        return nullptr;
    }

    const size_t byteSize = sizeof(VertexData) * outTotalVertices;
    auto resource = dxCommon->CreateBufferResource(byteSize);
    if (!resource) {
        return nullptr;
    }

    VertexData* mapped = nullptr;
    HRESULT hr = resource->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
    if (!IRUFEMI_CHECK_HR(hr, "CreateCombinedBindPoseVertexBuffer: Failed to map vertex buffer.") || !mapped) {
        return nullptr;
    }

    size_t offset = 0;
    for (const auto& mesh : model.meshes) {
        if (!mesh.vertices.empty()) {
            std::memcpy(mapped + offset, mesh.vertices.data(), sizeof(VertexData) * mesh.vertices.size());
            offset += mesh.vertices.size();
        }
    }
    resource->Unmap(0, nullptr);
    return resource;
}

} // namespace Irufemi
