#include "Renderer/Object/2D/Primitive/Primitive2DObject.h"
#include <cstdint>
#include "Renderer/Camera/CameraManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/UI/DebugUI.h"
#include "Renderer/DrawManager.h"
#include "Resource/Texture/TextureManager.h"

#include <algorithm>
#include <cmath>
#include "Core/Math/MathFunction.h"

#ifdef USE_IMGUI
#include "imgui/imgui.h"
#endif

#include <string>

namespace Irufemi {

// --- 外部依存マネージャの静的初期化 ---
TextureManager* Primitive2DObject::textureManager_ = nullptr;
DrawManager* Primitive2DObject::drawManager_ = nullptr;
DebugUI* Primitive2DObject::ui_ = nullptr;
IrufemiEngine* Primitive2DObject::engine_ = nullptr;

// --- Initialize / Update / Draw ---

void Primitive2DObject::Initialize(Primitive2DType type, const std::string& textureName) {
    resource_ = std::make_unique<Object2DResource>();
    type_ = type;
    isMeshDirty_ = true;

    // デフォルトマテリアル設定
    resource_->GetMaterialData()->color = {1.0f, 1.0f, 1.0f, 1.0f};
    resource_->GetMaterialData()->enableLighting = false;

    SetTexture(textureName);

    Update();
}

void Primitive2DObject::Update() {
    if (isMeshDirty_) {
        RebuildMesh();
        isMeshDirty_ = false;
    }

    if (auto* engine = GetEngineInstance(); resource_ && engine) {
        if (CameraManager* camM = engine->GetCameraManager()) {
            if (Camera* activeCam = camM->GetActiveCamera()) {
                resource_->UpdateTransform(*activeCam);
            }
        }
    }
}

void Primitive2DObject::SyncBeforeDraw() {
    if (resource_) {
        resource_->SyncBeforeDraw();
    }
}

void Primitive2DObject::Draw() {
    auto* drawM = GetDrawManagerInstance();
    if (!resource_ || !drawM) {
        return;
    }

    SyncBeforeDraw();

    if (layer_ >= UILayer::SystemOverlay) {
        drawM->SubmitTopMostSprite(resource_.get(), sortingOrder_, layer_);
    } else {
        drawM->SubmitSprite(resource_.get(), sortingOrder_, layer_); // 通常2D描画
    }
}

// --- Debug ---

void Primitive2DObject::Debug(const char* label) {
#ifdef USE_IMGUI
    auto* ui = GetDebugUIInstance();
    if (!ui || !resource_) {
        return;
    }

    ImGui::Begin(label);

    const char* shapeNames[] = {"Rect", "Triangle", "Circle", "Ring", "Line"};
    int32_t currentShape = static_cast<int32_t>(type_);
    if (ImGui::Combo("Shape", &currentShape, shapeNames, IM_ARRAYSIZE(shapeNames))) {
        SetShape(static_cast<Irufemi::Primitive2DType>(currentShape));
    }

    // --- Irufemi::Transform & Size ---
    if (ImGui::CollapsingHeader("Transform & Layout", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::DragFloat2("Size", &size_.x, 1.0f)) {
            SetSize(size_);
        }
        if (ImGui::DragFloat2("Pivot", &pivot_.x, 0.01f, 0.0f, 1.0f)) {
            SetPivot(pivot_);
        }

        Irufemi::Vector3 pos = GetPosition();
        if (ImGui::DragFloat3("Position", &pos.x, 1.0f)) {
            SetPosition(pos);
        }

        Irufemi::Vector3 rot = GetRotation();
        if (ImGui::DragFloat3("Rotation", &rot.x, 0.01f)) {
            resource_->EditTransform().rotate = rot;
        }

        Irufemi::Vector3 scale = GetScale();
        if (ImGui::DragFloat3("Scale", &scale.x, 0.01f)) {
            SetScale(scale);
        }
    }

    // --- Shape Params ---
    if (type_ == Irufemi::Primitive2DType::Ring || type_ == Irufemi::Primitive2DType::Line) {
        if (ImGui::DragFloat("Thickness", &thickness_, 1.0f, 1.0f, 1000.0f)) {
            SetThickness(thickness_);
        }
    }
    if (type_ == Irufemi::Primitive2DType::Circle || type_ == Irufemi::Primitive2DType::Ring) {
        int32_t sub = static_cast<int32_t>(subdivision_);
        if (ImGui::DragInt("Subdivision", &sub, 1, 3, 128)) {
            subdivision_ = static_cast<uint32_t>(sub);
            isMeshDirty_ = true;
        }
    }

    // --- Material ---
    if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (auto* mat = resource_->GetMaterialData()) {
            ImGui::ColorEdit4("Color", &mat->color.x);
        }

        if (auto* texM = GetTextureManagerInstance()) {
            const int32_t prevTextureIndex = selectedTextureIndex_;
            ui->DebugTexture(resource_.get(), selectedTextureIndex_);
            if (selectedTextureIndex_ != prevTextureIndex) {
                auto names = texM->GetTextureNamesForDebug();
                if (selectedTextureIndex_ >= 0 && selectedTextureIndex_ < static_cast<int32_t>(names.size())) {
                    SetTexture(names[selectedTextureIndex_]);
                }
            }
        }
    }

    if (ImGui::Checkbox("Top Most", &isTopMost_)) {
        SetTopMost(isTopMost_);
    }

    ImGui::End();
#endif
}

// --- Setters ---

void Primitive2DObject::SetShape(Irufemi::Primitive2DType type) {
    if (type_ != type) {
        type_ = type;
        isMeshDirty_ = true;
    }
}

void Primitive2DObject::SetSubdivision(uint32_t subdiv) {
    if (subdivision_ != subdiv) {
        subdivision_ = subdiv;
        isMeshDirty_ = true;
    }
}

void Primitive2DObject::SetSize(const Irufemi::Vector2& size) {
    if (size_.x != size.x || size_.y != size.y) {
        size_ = size;
        isMeshDirty_ = true;
    }
}

void Primitive2DObject::SetPivot(const Irufemi::Vector2& pivot) {
    if (pivot_.x != pivot.x || pivot_.y != pivot.y) {
        pivot_ = pivot;
        isMeshDirty_ = true;
    }
}

void Primitive2DObject::SetPosition(const Irufemi::Vector3& position) {
    if (resource_) {
        resource_->EditTransform().translate = position;
    }
}

void Primitive2DObject::SetRotationZ(float rad) {
    if (resource_) {
        resource_->EditTransform().rotate.z = rad;
    }
}

void Primitive2DObject::SetScale(const Irufemi::Vector3& scale) {
    if (resource_) {
        resource_->EditTransform().scale = scale;
    }
}

void Primitive2DObject::SetColor(const Irufemi::Vector4& color) {
    if (resource_) {
        resource_->GetMaterialData()->color = color;
    }
}

void Primitive2DObject::SetTexture(const std::string& textureName) {
    if (auto* texM = GetTextureManagerInstance()) {
        ResourceHandle handle = texM->LoadTexture(textureName);
        if (resource_) {
            resource_->SetTextureHandle(handle);
            resource_->GetMaterialData()->hasTexture = true;
        }

        auto names = texM->GetTextureNamesForDebug();
        auto it = std::find(names.begin(), names.end(), textureName);
        if (it != names.end()) {
            selectedTextureIndex_ = static_cast<int32_t>(std::distance(names.begin(), it));
        }
    }
}

void Primitive2DObject::SetThickness(float thickness) {
    thickness_ = thickness;
    if (type_ == Irufemi::Primitive2DType::Ring || type_ == Irufemi::Primitive2DType::Line) {
        isMeshDirty_ = true;
    }
}

// --- Mesh Builders ---

void Primitive2DObject::RebuildMesh() {
    if (!resource_) {
        return;
    }

    resource_->EditVertexDataList().clear();
    resource_->EditIndexDataList().clear();

    switch (type_) {
    case Irufemi::Primitive2DType::Rect:
        BuildRect();
        break;
    case Irufemi::Primitive2DType::Triangle:
        BuildTriangle();
        break;
    case Irufemi::Primitive2DType::Circle:
        BuildCircle(subdivision_);
        break;
    case Irufemi::Primitive2DType::Ring:
        BuildRing(subdivision_);
        break;
    case Irufemi::Primitive2DType::Line:
        BuildLine();
        break;
    }

    // Capacity に基づく最適なリソース生成または維持
    resource_->CreateResource();
    resource_->Map();
    resource_->MarkAsDirty(); // SyncBeforeDraw で GPU へ転送させる
}

void Primitive2DObject::BuildRect() {
    // pivotを基準にしたローカルのAABBを計算
    // 左上: (0,0) で pivot=(0,0) の場合、左=0, 右=size.x, 上=0, 下=size.y
    // 中心: pivot=(0.5, 0.5) の場合、左=-size.x/2, 右=size.x/2, 上=-size.y/2, 下=size.y/2
    float left = -size_.x * pivot_.x;
    float right = size_.x * (1.0f - pivot_.x);
    float top = -size_.y * pivot_.y;
    float bottom = size_.y * (1.0f - pivot_.y);

    resource_->EditVertexDataList() = {
        {{left, top, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},    // 左上
        {{right, top, 0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},   // 右上
        {{left, bottom, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}, // 左下
        {{right, bottom, 0.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}} // 右下
    };

    resource_->EditIndexDataList() = {0, 1, 3, 0, 3, 2};
}

void Primitive2DObject::BuildTriangle() {
    float left = -size_.x * pivot_.x;
    float right = size_.x * (1.0f - pivot_.x);
    float top = -size_.y * pivot_.y;
    float bottom = size_.y * (1.0f - pivot_.y);
    float centerX = left + size_.x * 0.5f;

    resource_->EditVertexDataList() = {
        {{centerX, top, 0.0f, 1.0f}, {0.5f, 0.0f}, {0.0f, 0.0f, -1.0f}},  // 上
        {{right, bottom, 0.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}, // 右下
        {{left, bottom, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}   // 左下
    };

    resource_->EditIndexDataList() = {0, 1, 2};
}

void Primitive2DObject::BuildCircle(uint32_t subdiv) {
    if (subdiv < 3) {
        subdiv = 3;
    }

    // サイズはXとYで楕円をサポート
    float radiusX = size_.x * 0.5f;
    float radiusY = size_.y * 0.5f;

    // ピボットからのオフセット計算（ローカルでの中心位置）
    // pivot=(0.5, 0.5) のとき offsetX=0, offsetY=0
    float offsetX = (0.5f - pivot_.x) * size_.x;
    float offsetY = (0.5f - pivot_.y) * size_.y;

    // 中心点
    resource_->EditVertexDataList().push_back({{offsetX, offsetY, 0.0f, 1.0f}, {0.5f, 0.5f}, {0.0f, 0.0f, -1.0f}});

    for (uint32_t i = 0; i <= subdiv; ++i) {
        float rate = static_cast<float>(i) / subdiv;
        float angle = rate * Irufemi::Math::TwoPI;
        float cosA = std::cos(angle);
        float sinA = std::sin(angle);

        float vx = offsetX + cosA * radiusX;
        float vy = offsetY + sinA * radiusY; // y軸下向き・上向きはエンジン規約に依存するが、ここでは標準的なsinを使用
        float u = cosA * 0.5f + 0.5f;
        float v = sinA * 0.5f + 0.5f;

        resource_->EditVertexDataList().push_back({{vx, vy, 0.0f, 1.0f}, {u, v}, {0.0f, 0.0f, -1.0f}});
    }

    for (uint32_t i = 0; i < subdiv; ++i) {
        resource_->EditIndexDataList().push_back(0); // 中心
        resource_->EditIndexDataList().push_back(i + 1);
        resource_->EditIndexDataList().push_back(i + 2);
    }
}

void Primitive2DObject::BuildRing(uint32_t subdiv) {
    if (subdiv < 3) {
        subdiv = 3;
    }

    float outerRadiusX = size_.x * 0.5f;
    float outerRadiusY = size_.y * 0.5f;

    // 内径は太さ(thickness_)分だけ小さい（ピクセル単位を想定）
    float innerRadiusX = (std::max)(0.0f, outerRadiusX - thickness_);
    float innerRadiusY = (std::max)(0.0f, outerRadiusY - thickness_);

    float offsetX = (0.5f - pivot_.x) * size_.x;
    float offsetY = (0.5f - pivot_.y) * size_.y;

    const float ratioX = (outerRadiusX > 1e-6f) ? (innerRadiusX / outerRadiusX) : 0.0f;
    const float ratioY = (outerRadiusY > 1e-6f) ? (innerRadiusY / outerRadiusY) : 0.0f;

    for (uint32_t i = 0; i <= subdiv; ++i) {
        float rate = static_cast<float>(i) / subdiv;
        float angle = rate * Irufemi::Math::TwoPI;
        float cosA = std::cos(angle);
        float sinA = std::sin(angle);

        // 内周頂点
        float inX = offsetX + cosA * innerRadiusX;
        float inY = offsetY + sinA * innerRadiusY;
        float uIn = cosA * 0.5f * ratioX + 0.5f;
        float vIn = sinA * 0.5f * ratioY + 0.5f;
        resource_->EditVertexDataList().push_back({{inX, inY, 0.0f, 1.0f}, {uIn, vIn}, {0.0f, 0.0f, -1.0f}});

        // 外周頂点
        float outX = offsetX + cosA * outerRadiusX;
        float outY = offsetY + sinA * outerRadiusY;
        float uOut = cosA * 0.5f + 0.5f;
        float vOut = sinA * 0.5f + 0.5f;
        resource_->EditVertexDataList().push_back({{outX, outY, 0.0f, 1.0f}, {uOut, vOut}, {0.0f, 0.0f, -1.0f}});
    }

    for (uint32_t i = 0; i < subdiv; ++i) {
        uint32_t p0 = i * 2;     // 内周 i
        uint32_t p1 = i * 2 + 1; // 外周 i
        uint32_t p2 = i * 2 + 2; // 内周 i+1
        uint32_t p3 = i * 2 + 3; // 外周 i+1

        // トライアングル1 (CW)
        resource_->EditIndexDataList().push_back(p0);
        resource_->EditIndexDataList().push_back(p1);
        resource_->EditIndexDataList().push_back(p3);
        // トライアングル2 (CW)
        resource_->EditIndexDataList().push_back(p0);
        resource_->EditIndexDataList().push_back(p3);
        resource_->EditIndexDataList().push_back(p2);
    }
}

void Primitive2DObject::BuildLine() {
    // Lineの仕様: size_.x を長さ、thickness_ を太さとする
    // pivotは長さに対する基準（例：pivot.x=0なら始点基準、0.5なら中心基準）
    // pivot.y は太さに対する基準

    float length = size_.x;
    float thick = thickness_;

    float left = -length * pivot_.x;
    float right = length * (1.0f - pivot_.x);
    float top = -thick * pivot_.y;
    float bottom = thick * (1.0f - pivot_.y);

    resource_->EditVertexDataList() = {
        {{left, top, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},    // 左上
        {{right, top, 0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},   // 右上
        {{left, bottom, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}, // 左下
        {{right, bottom, 0.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}} // 右下
    };

    resource_->EditIndexDataList() = {0, 1, 3, 0, 3, 2};
}

} // namespace Irufemi
