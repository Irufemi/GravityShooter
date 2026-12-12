#include "Framework/Component/Utility/SplineComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include "Renderer/Object/Line/LineClass.h"
#include <algorithm>
#include <cmath>

namespace Irufemi {

void SplineComponent::OnRegisterProperties() {
    // 拡張した Float3Array を使ってウェイポイントをプロパティに登録
    RegisterProperty("Waypoints", &waypoints_);
    RegisterProperty("Curve Type (0:CatmullRom 1:Bezier)", &curveType_);
    RegisterProperty("Bezier In Tangents", &inTangents_);
    RegisterProperty("Bezier Out Tangents", &outTangents_);
    RegisterProperty("Draw Debug Rail", &drawDebugRail_);
    RegisterProperty("Draw Debug Nodes", &drawDebugNodes_);
    RegisterProperty("Draw Bezier Handles", &drawBezierHandles_);
    RegisterPropertyRange("Node Radius", &nodeRadius_, 0.1f, 5.0f);
}

void SplineComponent::SetWaypoints(const std::vector<Irufemi::Vector3>& points) {
    waypoints_ = points;
    if (GetCurveType() == SplineCurveType::CubicBezier) {
        EnsureBezierTangentCount();
    }
    if (editingHandleWaypointIndex_ >= static_cast<int32_t>(waypoints_.size())) {
        editingHandleWaypointIndex_ = -1;
    }
    UpdateDistanceTable();
}

void SplineComponent::SetCurveType(SplineCurveType type) {
    curveType_ = static_cast<int32_t>(type);
    if (type == SplineCurveType::CubicBezier) {
        if (inTangents_.size() != waypoints_.size() || outTangents_.size() != waypoints_.size()) {
            GenerateAutoBezierTangents();
            return;
        }
    } else {
        editingHandleWaypointIndex_ = -1;
    }
    UpdateDistanceTable();
}

void SplineComponent::GenerateAutoBezierTangents() {
    const size_t n = waypoints_.size();
    inTangents_.assign(n, {0.0f, 0.0f, 0.0f});
    outTangents_.assign(n, {0.0f, 0.0f, 0.0f});

    if (n < 2) {
        UpdateDistanceTable();
        return;
    }

    for (size_t i = 0; i < n; ++i) {
        Irufemi::Vector3 outT{};
        if (i == 0) {
            outT.x = (waypoints_[1].x - waypoints_[0].x) / 3.0f;
            outT.y = (waypoints_[1].y - waypoints_[0].y) / 3.0f;
            outT.z = (waypoints_[1].z - waypoints_[0].z) / 3.0f;
        } else if (i + 1 == n) {
            outT.x = (waypoints_[n - 1].x - waypoints_[n - 2].x) / 3.0f;
            outT.y = (waypoints_[n - 1].y - waypoints_[n - 2].y) / 3.0f;
            outT.z = (waypoints_[n - 1].z - waypoints_[n - 2].z) / 3.0f;
        } else {
            // Catmull-Rom 相当の滑らかな接線: (P_{i+1} - P_{i-1}) / 6
            outT.x = (waypoints_[i + 1].x - waypoints_[i - 1].x) / 6.0f;
            outT.y = (waypoints_[i + 1].y - waypoints_[i - 1].y) / 6.0f;
            outT.z = (waypoints_[i + 1].z - waypoints_[i - 1].z) / 6.0f;
        }
        outTangents_[i] = outT;
        inTangents_[i] = {-outT.x, -outT.y, -outT.z};
    }

    UpdateDistanceTable();
}

void SplineComponent::EnsureBezierTangentCount() {
    const size_t n = waypoints_.size();
    if (inTangents_.size() == n && outTangents_.size() == n) {
        return;
    }

    const size_t prevSize = (std::min)(inTangents_.size(), outTangents_.size());
    inTangents_.resize(n, {0.0f, 0.0f, 0.0f});
    outTangents_.resize(n, {0.0f, 0.0f, 0.0f});

    if (n >= 2) {
        for (size_t i = prevSize; i < n; ++i) {
            Irufemi::Vector3 outT{};
            if (i == 0) {
                outT = {(waypoints_[1].x - waypoints_[0].x) / 3.0f, (waypoints_[1].y - waypoints_[0].y) / 3.0f,
                        (waypoints_[1].z - waypoints_[0].z) / 3.0f};
            } else {
                outT = {(waypoints_[i].x - waypoints_[i - 1].x) / 3.0f, (waypoints_[i].y - waypoints_[i - 1].y) / 3.0f,
                        (waypoints_[i].z - waypoints_[i - 1].z) / 3.0f};
            }
            outTangents_[i] = outT;
            inTangents_[i] = {-outT.x, -outT.y, -outT.z};
        }
    }
}

void SplineComponent::SetInTangent(size_t index, const Irufemi::Vector3& tangent, bool mirror) {
    EnsureBezierTangentCount();
    if (index >= inTangents_.size()) {
        return;
    }
    inTangents_[index] = tangent;
    if (mirror && index < outTangents_.size()) {
        outTangents_[index] = {-tangent.x, -tangent.y, -tangent.z};
    }
    UpdateDistanceTable();
}

void SplineComponent::SetOutTangent(size_t index, const Irufemi::Vector3& tangent, bool mirror) {
    EnsureBezierTangentCount();
    if (index >= outTangents_.size()) {
        return;
    }
    outTangents_[index] = tangent;
    if (mirror && index < inTangents_.size()) {
        inTangents_[index] = {-tangent.x, -tangent.y, -tangent.z};
    }
    UpdateDistanceTable();
}

void SplineComponent::Initialize() {
    OnAwake();
}

void SplineComponent::OnAwake() {
    debugLineBatch_ = std::make_unique<Line3DBatch>();
    debugLineBatch_->Initialize();
    UpdateDistanceTable();
}

void SplineComponent::Update() {
    // 既存の子オブジェクトが存在する場合のみ後方互換で同期（基本は空なので即リターン）
    if (gameObject_ && !gameObject_->GetChildren().empty()) {
        UpdateWaypointsFromChildren();
    }
}

void SplineComponent::Draw() {
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    if (drawDebugRail_ && debugLineBatch_ && waypoints_.size() >= 2) {
        debugLineBatch_->ClearInstances();
        const int32_t segments = 100;
        Irufemi::Vector4 color = {0.0f, 1.0f, 0.0f, 1.0f}; // 緑色
        Irufemi::Vector3 prevPos = GetPointAt(0.0f);

        for (int32_t i = 1; i <= segments; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(segments);
            Irufemi::Vector3 currentPos = GetPointAt(t);
            debugLineBatch_->AddInstance(prevPos, currentPos, color);
            prevPos = currentPos;
        }

        // CubicBezier 時は各ウェイポイントの In/Out 接線ハンドル補助線も同バッチで描画
        if (GetCurveType() == SplineCurveType::CubicBezier && drawBezierHandles_) {
            const Irufemi::Vector4 inLineColor = {1.0f, 0.3f, 0.9f, 1.0f};  // マゼンタ (In)
            const Irufemi::Vector4 outLineColor = {1.0f, 0.6f, 0.1f, 1.0f}; // オレンジ (Out)
            for (size_t i = 0; i < waypoints_.size(); ++i) {
                const auto& wp = waypoints_[i];
                if (i > 0 && i < inTangents_.size()) {
                    Irufemi::Vector3 handlePos = {wp.x + inTangents_[i].x, wp.y + inTangents_[i].y,
                                                  wp.z + inTangents_[i].z};
                    debugLineBatch_->AddInstance(wp, handlePos, inLineColor);
                }
                if (i + 1 < waypoints_.size() && i < outTangents_.size()) {
                    Irufemi::Vector3 handlePos = {wp.x + outTangents_[i].x, wp.y + outTangents_[i].y,
                                                  wp.z + outTangents_[i].z};
                    debugLineBatch_->AddInstance(wp, handlePos, outLineColor);
                }
            }
        }

        debugLineBatch_->BuildInstanceBuffer();
        debugLineBatch_->Update();

        debugLineBatch_->SyncBeforeDraw();
        debugLineBatch_->Draw();
    }

    // ウェイポイント球体ギズモ（およびベジェハンドル先端ギズモ）の一括描画
    if (drawDebugNodes_ && gameObject_ && !waypoints_.empty()) {
        if (auto scene = gameObject_->GetScene()) {
            if (auto engine = scene->GetEngine()) {
                if (auto debugRenderer = engine->GetDebugPrimitiveRenderer()) {
                    const Irufemi::Vector4 normalColor = {1.0f, 1.0f, 0.0f, 1.0f};   // 黄色 (中間点)
                    const Irufemi::Vector4 startColor = {0.0f, 0.8f, 1.0f, 1.0f};    // シアン (始点)
                    const Irufemi::Vector4 endColor = {1.0f, 0.2f, 0.2f, 1.0f};      // 赤 (終点)
                    const Irufemi::Vector4 inHandleColor = {1.0f, 0.3f, 0.9f, 1.0f}; // マゼンタ (In)
                    const Irufemi::Vector4 outHandleColor = {1.0f, 0.6f, 0.1f, 1.0f}; // オレンジ (Out)
                    const Irufemi::Vector4 activeHandleColor = {0.2f, 1.0f, 1.0f, 1.0f}; // 選択中ハイライト
                    const float handleRadius = nodeRadius_ * 0.6f;

                    for (size_t i = 0; i < waypoints_.size(); ++i) {
                        Irufemi::Vector4 c =
                            (i == 0) ? startColor : ((i == waypoints_.size() - 1) ? endColor : normalColor);
                        debugRenderer->AddSphere(waypoints_[i], nodeRadius_, c, DebugCategory::Path);

                        if (GetCurveType() == SplineCurveType::CubicBezier && drawBezierHandles_) {
                            const auto& wp = waypoints_[i];
                            if (i > 0 && i < inTangents_.size()) {
                                const bool isSelected =
                                    (editingHandleWaypointIndex_ == static_cast<int32_t>(i)) && !editingHandleIsOut_;
                                Irufemi::Vector3 handlePos = {wp.x + inTangents_[i].x, wp.y + inTangents_[i].y,
                                                              wp.z + inTangents_[i].z};
                                debugRenderer->AddSphere(handlePos, isSelected ? nodeRadius_ * 0.85f : handleRadius,
                                                         isSelected ? activeHandleColor : inHandleColor,
                                                         DebugCategory::Path);
                            }
                            if (i + 1 < waypoints_.size() && i < outTangents_.size()) {
                                const bool isSelected =
                                    (editingHandleWaypointIndex_ == static_cast<int32_t>(i)) && editingHandleIsOut_;
                                Irufemi::Vector3 handlePos = {wp.x + outTangents_[i].x, wp.y + outTangents_[i].y,
                                                              wp.z + outTangents_[i].z};
                                debugRenderer->AddSphere(handlePos, isSelected ? nodeRadius_ * 0.85f : handleRadius,
                                                         isSelected ? activeHandleColor : outHandleColor,
                                                         DebugCategory::Path);
                            }
                        }
                    }
                }
            }
        }
    }
#endif
}

Irufemi::Vector3 SplineComponent::GetPointAt(float t) const {
    if (waypoints_.empty()) {
        return {0.0f, 0.0f, 0.0f};
    }
    if (waypoints_.size() == 1) {
        return waypoints_[0];
    }

    t = std::clamp(t, 0.0f, 1.0f);

    // セグメント数
    int32_t segments = static_cast<int32_t>(waypoints_.size()) - 1;
    // 現在のtが属するセグメント
    float scaledT = t * segments;
    int32_t index = static_cast<int32_t>(scaledT);
    if (index >= segments) {
        index = segments - 1;
        scaledT = static_cast<float>(segments);
    }

    // セグメント内のローカルt (0.0 ~ 1.0)
    float localT = scaledT - index;

    if (GetCurveType() == SplineCurveType::CubicBezier) {
        const size_t i0 = static_cast<size_t>(index);
        const size_t i1 = static_cast<size_t>(index + 1);
        const Irufemi::Vector3& p0 = waypoints_[i0];
        const Irufemi::Vector3& p3 = waypoints_[i1];
        const Irufemi::Vector3 outT = (i0 < outTangents_.size()) ? outTangents_[i0] : Irufemi::Vector3{0.0f, 0.0f, 0.0f};
        const Irufemi::Vector3 inT = (i1 < inTangents_.size()) ? inTangents_[i1] : Irufemi::Vector3{0.0f, 0.0f, 0.0f};
        const Irufemi::Vector3 c1 = {p0.x + outT.x, p0.y + outT.y, p0.z + outT.z};
        const Irufemi::Vector3 c2 = {p3.x + inT.x, p3.y + inT.y, p3.z + inT.z};

        const float u = localT;
        const float oneMinusU = 1.0f - u;
        const float b0 = oneMinusU * oneMinusU * oneMinusU;
        const float b1 = 3.0f * oneMinusU * oneMinusU * u;
        const float b2 = 3.0f * oneMinusU * u * u;
        const float b3 = u * u * u;

        return {b0 * p0.x + b1 * c1.x + b2 * c2.x + b3 * p3.x, b0 * p0.y + b1 * c1.y + b2 * c2.y + b3 * p3.y,
                b0 * p0.z + b1 * c1.z + b2 * c2.z + b3 * p3.z};
    }

    // Catmull-Rom スプライン補間のための制御点4つを取得
    Irufemi::Vector3 p0 = waypoints_[(std::max)(0, index - 1)];
    Irufemi::Vector3 p1 = waypoints_[index];
    Irufemi::Vector3 p2 = waypoints_[(std::min)(segments, index + 1)];
    Irufemi::Vector3 p3 = waypoints_[(std::min)(segments, index + 2)];

    float t2 = localT * localT;
    float t3 = t2 * localT;

    Irufemi::Vector3 result;
    result.x = 0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * localT + (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                       (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);

    result.y = 0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * localT + (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 +
                       (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);

    result.z = 0.5f * ((2.0f * p1.z) + (-p0.z + p2.z) * localT + (2.0f * p0.z - 5.0f * p1.z + 4.0f * p2.z - p3.z) * t2 +
                       (-p0.z + 3.0f * p1.z - 3.0f * p2.z + p3.z) * t3);

    return result;
}

Irufemi::Vector3 SplineComponent::GetTangentAt(float t) const {
    if (waypoints_.size() < 2) {
        return {0.0f, 0.0f, 1.0f}; // デフォルトの進行方向
    }

    t = std::clamp(t, 0.0f, 1.0f);

    int32_t segments = static_cast<int32_t>(waypoints_.size()) - 1;
    float scaledT = t * segments;
    int32_t index = static_cast<int32_t>(scaledT);
    if (index >= segments) {
        index = segments - 1;
        scaledT = static_cast<float>(segments);
    }

    float localT = scaledT - index;

    if (GetCurveType() == SplineCurveType::CubicBezier) {
        const size_t i0 = static_cast<size_t>(index);
        const size_t i1 = static_cast<size_t>(index + 1);
        const Irufemi::Vector3& p0 = waypoints_[i0];
        const Irufemi::Vector3& p3 = waypoints_[i1];
        const Irufemi::Vector3 outT = (i0 < outTangents_.size()) ? outTangents_[i0] : Irufemi::Vector3{0.0f, 0.0f, 0.0f};
        const Irufemi::Vector3 inT = (i1 < inTangents_.size()) ? inTangents_[i1] : Irufemi::Vector3{0.0f, 0.0f, 0.0f};
        const Irufemi::Vector3 c1 = {p0.x + outT.x, p0.y + outT.y, p0.z + outT.z};
        const Irufemi::Vector3 c2 = {p3.x + inT.x, p3.y + inT.y, p3.z + inT.z};

        // 三次ベジェ曲線の1階微分: B'(u) = 3(1-u)^2(c1-p0) + 6(1-u)u(c2-c1) + 3u^2(p3-c2)
        const float u = localT;
        const float oneMinusU = 1.0f - u;
        const float d0 = 3.0f * oneMinusU * oneMinusU;
        const float d1 = 6.0f * oneMinusU * u;
        const float d2 = 3.0f * u * u;

        Irufemi::Vector3 tangent = {
            d0 * (c1.x - p0.x) + d1 * (c2.x - c1.x) + d2 * (p3.x - c2.x),
            d0 * (c1.y - p0.y) + d1 * (c2.y - c1.y) + d2 * (p3.y - c2.y),
            d0 * (c1.z - p0.z) + d1 * (c2.z - c1.z) + d2 * (p3.z - c2.z),
        };

        float length = std::sqrt(tangent.x * tangent.x + tangent.y * tangent.y + tangent.z * tangent.z);
        if (length > 0.0001f) {
            return {tangent.x / length, tangent.y / length, tangent.z / length};
        }
        // ハンドル長がゼロに近い退化ケースは端点間ベクトルへ安全フォールバック
        Irufemi::Vector3 chord = {p3.x - p0.x, p3.y - p0.y, p3.z - p0.z};
        float chordLen = std::sqrt(chord.x * chord.x + chord.y * chord.y + chord.z * chord.z);
        if (chordLen > 0.0001f) {
            return {chord.x / chordLen, chord.y / chordLen, chord.z / chordLen};
        }
        return {0.0f, 0.0f, 1.0f};
    }

    // Catmull-Rom スプラインの4制御点
    Irufemi::Vector3 p0 = waypoints_[(std::max)(0, index - 1)];
    Irufemi::Vector3 p1 = waypoints_[index];
    Irufemi::Vector3 p2 = waypoints_[(std::min)(segments, index + 1)];
    Irufemi::Vector3 p3 = waypoints_[(std::min)(segments, index + 2)];

    // Catmull-Rom スプラインの代数導関数（一次微分による高精度な接線算出）
    // p'(u) = 0.5 * ((-p0 + p2) + 2(2p0 - 5p1 + 4p2 - p3)u + 3(-p0 + 3p1 - 3p2 + p3)u^2)
    float u = localT;
    float u2 = u * u;

    Irufemi::Vector3 tangent;
    tangent.x = 0.5f * ((-p0.x + p2.x) + 2.0f * (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * u +
                        3.0f * (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * u2);
    tangent.y = 0.5f * ((-p0.y + p2.y) + 2.0f * (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * u +
                        3.0f * (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * u2);
    tangent.z = 0.5f * ((-p0.z + p2.z) + 2.0f * (2.0f * p0.z - 5.0f * p1.z + 4.0f * p2.z - p3.z) * u +
                        3.0f * (-p0.z + 3.0f * p1.z - 3.0f * p2.z + p3.z) * u2);

    float length = std::sqrt(tangent.x * tangent.x + tangent.y * tangent.y + tangent.z * tangent.z);
    if (length > 0.0001f) {
        tangent.x /= length;
        tangent.y /= length;
        tangent.z /= length;
    } else {
        tangent = {0.0f, 0.0f, 1.0f};
    }

    return tangent;
}

void SplineComponent::UpdateWaypointsFromChildren() {
    if (!gameObject_) {
        return;
    }
    auto children = gameObject_->GetChildren();

    if (!children.empty()) {
        bool changed = false;
        if (children.size() != lastChildCount_) {
            changed = true;
            lastChildCount_ = static_cast<int32_t>(children.size());
        } else {
            // Check if any position changed (simple check)
            for (size_t i = 0; i < children.size() && i < waypoints_.size(); ++i) {
                if (auto transform = children[i]->GetComponent<TransformComponent>()) {
                    Irufemi::Vector3 pos = transform->GetPosition();
                    if (std::abs(pos.x - waypoints_[i].x) > 0.001f || std::abs(pos.y - waypoints_[i].y) > 0.001f ||
                        std::abs(pos.z - waypoints_[i].z) > 0.001f) {
                        changed = true;
                        break;
                    }
                }
            }
        }

        if (changed) {
            waypoints_.clear();
            for (const auto& child : children) {
                if (auto transform = child->GetComponent<TransformComponent>()) {
                    waypoints_.push_back(transform->GetPosition());
                }
            }
            UpdateDistanceTable();
        }
    }
}

void SplineComponent::UpdateDistanceTable() {
    distanceLUT_.clear();
    distanceLUT_.push_back(0.0f);
    totalLength_ = 0.0f;

    if (waypoints_.size() < 2) {
        return;
    }

    int32_t numSamples = (std::max)(10, static_cast<int32_t>(waypoints_.size()) * 20);
    Irufemi::Vector3 prevPos = GetPointAt(0.0f);
    for (int32_t i = 1; i <= numSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(numSamples);
        Irufemi::Vector3 currPos = GetPointAt(t);
        Irufemi::Vector3 diff = {currPos.x - prevPos.x, currPos.y - prevPos.y, currPos.z - prevPos.z};
        float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
        totalLength_ += dist;
        distanceLUT_.push_back(totalLength_);
        prevPos = currPos;
    }
}

float SplineComponent::GetTotalLength() const {
    if (distanceLUT_.empty() && waypoints_.size() >= 2) {
        const_cast<SplineComponent*>(this)->UpdateDistanceTable();
    }
    return totalLength_;
}

Irufemi::Vector3 SplineComponent::GetPointAtDistance(float distance) const {
    if (waypoints_.empty()) {
        return {0.0f, 0.0f, 0.0f};
    }
    if (waypoints_.size() == 1 || distanceLUT_.empty() || totalLength_ <= 0.0f) {
        return waypoints_[0];
    }

    float t = 0.0f;
    if (distance < 0.0f) {
        // 始点より手前の負の距離（イントロ疾走区間）：始点から接線逆方向へ線形外挿
        Irufemi::Vector3 startPos = GetPointAt(0.0f);
        Irufemi::Vector3 startTangent = GetTangentAt(0.0f);
        return {startPos.x + startTangent.x * distance, startPos.y + startTangent.y * distance,
                startPos.z + startTangent.z * distance};
    } else if (distance >= totalLength_) {
        t = 1.0f;
    } else {
        int32_t numSamples = static_cast<int32_t>(distanceLUT_.size()) - 1;
        for (int32_t i = 0; i < numSamples; ++i) {
            if (distanceLUT_[i] <= distance && distance <= distanceLUT_[i + 1]) {
                float diff = distanceLUT_[i + 1] - distanceLUT_[i];
                float ratio = (diff > 0.0001f) ? ((distance - distanceLUT_[i]) / diff) : 0.0f;
                t = (static_cast<float>(i) + ratio) / static_cast<float>(numSamples);
                break;
            }
        }
    }
    return GetPointAt(t);
}

Irufemi::Vector3 SplineComponent::GetTangentAtDistance(float distance) const {
    if (waypoints_.size() < 2) {
        return {0.0f, 0.0f, 1.0f};
    }

    if (distanceLUT_.empty() || totalLength_ <= 0.0f || distance <= 0.0f) {
        return GetTangentAt(0.0f);
    }

    float t = 0.0f;
    if (distance <= 0.0f) {
        t = 0.0f;
    } else if (distance >= totalLength_) {
        t = 1.0f;
    } else {
        int32_t numSamples = static_cast<int32_t>(distanceLUT_.size()) - 1;
        for (int32_t i = 0; i < numSamples; ++i) {
            if (distanceLUT_[i] <= distance && distance <= distanceLUT_[i + 1]) {
                float diff = distanceLUT_[i + 1] - distanceLUT_[i];
                float ratio = (diff > 0.0001f) ? ((distance - distanceLUT_[i]) / diff) : 0.0f;
                t = (static_cast<float>(i) + ratio) / static_cast<float>(numSamples);
                break;
            }
        }
    }
    return GetTangentAt(t);
}

} // namespace Irufemi
