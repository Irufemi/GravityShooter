#include "Renderer/Object/2D/Sprite/Sprite.h"
#include <cstdint>

#include "Framework/UI/DebugUI.h"
#include "Resource/Texture/TextureManager.h"
#include "Renderer/DrawManager.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/Camera/CameraManager.h"
#include "Core/Math/Math.h"

#include <algorithm>

namespace Irufemi {

TextureManager* Sprite::textureManager_ = nullptr;
DrawManager* Sprite::drawManager_ = nullptr;
DebugUI* Sprite::ui_ = nullptr;
CameraManager* Sprite::cameraManager_ = nullptr;

void Sprite::Initialize(const std::string& textureName) {
    auto* texMgr = GetTextureManagerInstance();
    auto* camMgr = GetCameraManagerInstance();

    resource_ = std::make_unique<Object2DResource>();
    if (texMgr) {
        resource_->SetTextureManager(texMgr);
    }

    // 頂点はユニットクワッド(0..1)に統一(サイズはscaleで与える)
    // 左下
    resource_->EditVertexDataList().push_back({{0.0f, 1.0f, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}});
    // 左上
    resource_->EditVertexDataList().push_back({{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.00}, {0.0f, 0.0f, -1.0f}});
    // 右下
    resource_->EditVertexDataList().push_back({{1.0f, 1.0f, 0.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}});
    // 右上
    resource_->EditVertexDataList().push_back({{1.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}});

    resource_->EditIndexDataList().push_back(0);
    resource_->EditIndexDataList().push_back(1);
    resource_->EditIndexDataList().push_back(2);
    resource_->EditIndexDataList().push_back(1);
    resource_->EditIndexDataList().push_back(3);
    resource_->EditIndexDataList().push_back(2);

    // リソースのメモリを確保
    resource_->CreateResource();

    // 書き込めるようにする
    resource_->Map();

    // データのコピー
    if (resource_->GetVertexData()) {
        std::copy(resource_->GetVertexDataList().begin(), resource_->GetVertexDataList().end(),
                  resource_->GetVertexData());
    }
    if (resource_->GetIndexData()) {
        std::copy(resource_->GetIndexDataList().begin(), resource_->GetIndexDataList().end(),
                  resource_->GetIndexData());
    }

    // VB/IB作成とMapが済んだ後に一度アンカーを頂点に反映しておく
    ApplyAnchorToVertices();

    // デフォルトサイズを設定(テクスチャがない場合や読み込み失敗時の保険)
    SetSize(size_.x, size_.y);

    // 初回の行列計算
    if (camMgr) {
        if (Camera* activeCam = camMgr->GetActiveCamera()) {
            resource_->UpdateTransform(*activeCam);
        }
    }

    // マテリアル
    if (resource_->GetMaterialData()) {
        resource_->GetMaterialData()->color = {1.0f, 1.0f, 1.0f, 1.0f};
        resource_->GetMaterialData()->enableLighting = false;
        resource_->GetMaterialData()->hasTexture = true;
        resource_->GetMaterialData()->lightingMode = 2;
        resource_->GetMaterialData()->uvTransform = Irufemi::Math::MakeIdentity4x4();
    }

    // テクスチャ設定
    if (texMgr) {
        if (resource_->GetTextureHandle().IsValid()) {
            texMgr->ReleaseTexture(resource_->GetTextureHandle());
        }
        resource_->SetTextureHandle(texMgr->LoadTexture(textureName));

        // テクスチャサイズを直接取得して描画サイズに反映
        uint32_t tw = 0, th = 0;
        if (texMgr->GetTextureSize(textureName, tw, th) && tw > 0 && th > 0) {
            textureSize_ = {static_cast<float>(tw), static_cast<float>(th)};
            SetSize(textureSize_.x, textureSize_.y);
            if (camMgr) {
                if (Camera* activeCam = camMgr->GetActiveCamera()) {
                    resource_->UpdateTransform(*activeCam);
                }
            }
        }

        // デバッグUI(コンボ)の初期インデックス決定
        auto textureNames = texMgr->GetTextureNamesForDebug();
        auto it = std::find(textureNames.begin(), textureNames.end(), textureName);
        selectedTextureIndex_ =
            (it != textureNames.end()) ? static_cast<int32_t>(std::distance(textureNames.begin(), it)) : 0;
    }
}

void Sprite::Update() {
    auto* camMgr = GetCameraManagerInstance();
    if (!resource_ || !camMgr) {
        return;
    }
    Camera* activeCam = camMgr->GetActiveCamera();
    if (!activeCam) {
        return;
    }

    // アンカーの変更を頂点へ反映
    ApplyAnchorToVertices();

    // 基本的な行列更新の前にスケールを適用
    resource_->EditTransform().scale = {size_.x * uiScale_, size_.y * uiScale_, 1.0f};
    resource_->UpdateTransform(*activeCam);

    // UV 変換(flip → crop → userUV)
    if (resource_->GetMaterialData()) {
        // userUV: 既存の uvTransform(回転/スクロール)
        Irufemi::Matrix4x4 userUV =
            Irufemi::Math::MakeAffineMatrix(resource_->GetUVTransform().scale, resource_->GetUVTransform().rotate,
                                            resource_->GetUVTransform().translate);

        // crop: px指定 → 正規化UVに変換
        Irufemi::Matrix4x4 cropUV = Irufemi::Math::MakeIdentity4x4();
        if (useTexRect_ && textureSize_.x > 0.0f && textureSize_.y > 0.0f) {
            float u0 = texRectLeftTop_.x / textureSize_.x;
            float v0 = texRectLeftTop_.y / textureSize_.y;
            float du = texRectSize_.x / textureSize_.x;
            float dv = texRectSize_.y / textureSize_.y;
            cropUV = Irufemi::Math::MakeAffineMatrix(Irufemi::Vector3{du, dv, 1.0f}, Irufemi::Vector3{0.0f, 0.0f, 0.0f},
                                                     Irufemi::Vector3{u0, v0, 0.0f});
        }

        // flip を最初に、次に crop、最後に userUV を適用
        Irufemi::Vector3 flipScale{isFlipX_ ? -1.0f : 1.0f, isFlipY_ ? -1.0f : 1.0f, 1.0f};
        Irufemi::Vector3 flipTrans{isFlipX_ ? 1.0f : 0.0f, isFlipY_ ? 1.0f : 0.0f, 0.0f};
        Irufemi::Matrix4x4 flipUV =
            Irufemi::Math::MakeAffineMatrix(flipScale, Irufemi::Vector3{0.0f, 0.0f, 0.0f}, flipTrans);

        Irufemi::Matrix4x4 base = Irufemi::Math::Multiply(cropUV, userUV);
        resource_->GetMaterialData()->uvTransform = Irufemi::Math::Multiply(flipUV, base);
    }

    // フラグ更新
    isDirty_ = false;
    lastViewMatrix_ = activeCam->GetViewMatrix();
    lastProjectionMatrix_ = activeCam->GetOrthographicMatrix();
}

void Sprite::SyncBeforeDraw() {
    if (resource_) {
        resource_->SyncBeforeDraw();
    }
}

void Sprite::Draw() {
    auto* drawMgr = GetDrawManagerInstance();
    auto* camMgr = GetCameraManagerInstance();
    if (!resource_ || !drawMgr || !camMgr) {
        return;
    }
    Camera* activeCam = camMgr->GetActiveCamera();
    if (!activeCam) {
        return;
    }

    // カメラの行列が変更されたか、オブジェクト自体が変更されたかチェック
    bool cameraChanged =
        (std::memcmp(&lastViewMatrix_, &activeCam->GetViewMatrix(), sizeof(Irufemi::Matrix4x4)) != 0 ||
         std::memcmp(&lastProjectionMatrix_, &activeCam->GetOrthographicMatrix(), sizeof(Irufemi::Matrix4x4)) != 0);

    if (isDirty_ || cameraChanged) {
        Update();
    }

    // --- 描画直前のバッファ同期 ---
    SyncBeforeDraw();

    if (layer_ >= UILayer::SystemOverlay) {
        drawMgr->SubmitTopMostSprite(resource_.get(), sortingOrder_, layer_);
    } else {
        drawMgr->SubmitSprite(resource_.get(), sortingOrder_, layer_);
    }
}

void Sprite::SetSize(float width, float height) {
    size_.x = width;
    size_.y = height;
    // 実サイズはscaleとuiScale_で表現
    if (resource_) {
        resource_->EditTransform().scale = {size_.x * uiScale_, size_.y * uiScale_, 1.0f};
    }
    isDirty_ = true;
}

Irufemi::Vector2 Sprite::GetPosition2D() const {
    if (!resource_) {
        return {0.0f, 0.0f};
    }
    return {resource_->GetTransform().translate.x, resource_->GetTransform().translate.y};
}

void Sprite::ApplyAnchorToVertices() {
    if (!resource_ || resource_->GetVertexDataList().size() < 4) {
        return;
    }

    // アンカーによるローカル頂点のずらし
    const float left = 0.0f - anchor_.x;
    const float right = 1.0f - anchor_.x;
    const float top = 0.0f - anchor_.y;
    const float bottom = 1.0f - anchor_.y;

    // 頂点の並び
    // 0: 左下, 1: 左上, 2: 右下, 3: 右上
    resource_->EditVertexDataList()[0].position = {left, bottom, 0.0f, 1.0f};
    resource_->EditVertexDataList()[1].position = {left, top, 0.0f, 1.0f};
    resource_->EditVertexDataList()[2].position = {right, bottom, 0.0f, 1.0f};
    resource_->EditVertexDataList()[3].position = {right, top, 0.0f, 1.0f};
}

bool Sprite::SetTextureRectPixels(int32_t x, int32_t y, int32_t w, int32_t h, bool autoResize) {
    if (textureSize_.x <= 0.0f || textureSize_.y <= 0.0f) {
        return false;
    }

    const int32_t texW = static_cast<int32_t>(textureSize_.x);
    const int32_t texH = static_cast<int32_t>(textureSize_.y);

    int32_t sx = std::clamp(x, 0, texW);
    int32_t sy = std::clamp(y, 0, texH);
    int32_t ex = std::clamp(sx + (std::max)(w, 0), 0, texW);
    int32_t ey = std::clamp(sy + (std::max)(h, 0), 0, texH);
    if (ex <= sx || ey <= sy) {
        return false;
    }

    texRectLeftTop_ = {static_cast<float>(sx), static_cast<float>(sy)};
    texRectSize_ = {static_cast<float>(ex - sx), static_cast<float>(ey - sy)};
    useTexRect_ = true;

    if (autoResize) {
        SetSize(texRectSize_.x, texRectSize_.y);
    }
    isDirty_ = true;
    return true;
}

void Sprite::ClearTextureRect() {
    useTexRect_ = false;
    texRectLeftTop_ = {0.0f, 0.0f};
    texRectSize_ = {0.0f, 0.0f};
    isDirty_ = true;
}

void Sprite::SetTexture(const std::string& textureName) {
    auto* texMgr = GetTextureManagerInstance();
    if (!resource_ || !texMgr) {
        return;
    }

    if (resource_->GetTextureHandle().IsValid()) {
        texMgr->ReleaseTexture(resource_->GetTextureHandle());
    }
    resource_->SetTextureHandle(texMgr->LoadTexture(textureName));

    // テクスチャサイズを直接取得して描画サイズに反映
    uint32_t tw = 0, th = 0;
    if (texMgr->GetTextureSize(textureName, tw, th) && tw > 0 && th > 0) {
        textureSize_ = {static_cast<float>(tw), static_cast<float>(th)};
        SetSize(textureSize_.x, textureSize_.y);

        // デバッグ用インデックスの更新
        auto textureNames = texMgr->GetTextureNamesForDebug();
        auto it = std::find(textureNames.begin(), textureNames.end(), textureName);
        selectedTextureIndex_ =
            (it != textureNames.end()) ? static_cast<int32_t>(std::distance(textureNames.begin(), it)) : 0;

        isDirty_ = true;
    }
}

std::string Sprite::GetTextureName() const {
    if (auto* texMgr = GetTextureManagerInstance()) {
        auto names = texMgr->GetTextureNamesForDebug();
        if (selectedTextureIndex_ >= 0 && selectedTextureIndex_ < static_cast<int32_t>(names.size())) {
            return names[selectedTextureIndex_];
        }
    }
    return "";
}

void Sprite::AdjustTextureSize() {
    auto* texMgr = GetTextureManagerInstance();
    if (!texMgr) {
        return;
    }

    auto names = texMgr->GetTextureNamesForDebug();
    if (names.empty()) {
        return;
    }

    selectedTextureIndex_ = std::clamp(selectedTextureIndex_, 0, static_cast<int32_t>(names.size()) - 1);

    uint32_t tw = 0, th = 0;
    if (texMgr->GetTextureSize(names[selectedTextureIndex_], tw, th) && tw > 0 && th > 0) {
        textureSize_ = {static_cast<float>(tw), static_cast<float>(th)};
        SetSize(textureSize_.x, textureSize_.y);
    }
}

void Sprite::Debug([[maybe_unused]] const char* spriteName) {
#if defined USE_IMGUI
    std::string name = std::string("Sprite: ") + spriteName;
    ImGui::Begin(name.c_str());

    if (ui_ && resource_) {
        // 2Dトランスフォーム・マテリアル・テクスチャ・反転設定のデバッグUI
        ui_->DebugTransform2D(resource_->EditTransform());
        ui_->DebugMaterialBy2D(resource_->GetMaterialData());
        ui_->DebugTexture(resource_.get(), selectedTextureIndex_);
        ui_->DebugUvTransform(resource_->EditUVTransform());

        ImGui::Checkbox("Flip X", &isFlipX_);
        ImGui::Checkbox("Flip Y", &isFlipY_);
        ImGui::Separator();

        // アンカー・表示サイズおよび算出矩形座標の表示・編集
        float a[2] = {anchor_.x, anchor_.y};
        if (ImGui::SliderFloat2("Anchor (0..1)", a, 0.0f, 1.0f)) {
            SetAnchor(a[0], a[1]);
        }
        if (ImGui::SmallButton("TopLeft (0,0)")) {
            SetAnchor(0.0f, 0.0f);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Center (0.5,0.5)")) {
            SetAnchor(0.5f, 0.5f);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("BottomRight (1,1)")) {
            SetAnchor(1.0f, 1.0f);
        }

        float sz[2] = {size_.x, size_.y};
        if (ImGui::DragFloat2("Size (px)", sz, 1.0f, 1.0f, 8192.0f)) {
            SetSize(sz[0], sz[1]);
        }

        const float left = resource_->GetTransform().translate.x - anchor_.x * size_.x;
        const float top = resource_->GetTransform().translate.y - anchor_.y * size_.y;
        const float right = left + size_.x;
        const float bottom = top + size_.y;
        ImGui::Text("Rect L=%.1f T=%.1f R=%.1f B=%.1f", left, top, right, bottom);

        // テクスチャ切り出し矩形（ピクセル指定）の有効化と編集
        if (ImGui::CollapsingHeader("Texture Rect (px)")) {
            bool enabled = useTexRect_;
            if (ImGui::Checkbox("Enable", &enabled)) {
                useTexRect_ = enabled;
                if (!useTexRect_) {
                    ClearTextureRect();
                }
            }
            int32_t lt[2] = {static_cast<int32_t>(texRectLeftTop_.x), static_cast<int32_t>(texRectLeftTop_.y)};
            int32_t szpx[2] = {static_cast<int32_t>(texRectSize_.x), static_cast<int32_t>(texRectSize_.y)};
            bool changed = false;
            changed |= ImGui::DragInt2("LeftTop", lt, 1);
            changed |= ImGui::DragInt2("Size", szpx, 1);
            if (changed && enabled) {
                SetTextureRectPixels(lt[0], lt[1], (std::max)(1, szpx[0]), (std::max)(1, szpx[1]), false);
            }
            if (ImGui::SmallButton("Reset Full")) {
                ClearTextureRect();
            }
            ImGui::Text("TexSize: (%.0f, %.0f)", textureSize_.x, textureSize_.y);
        }
    }
    ImGui::End();
#endif
    Update();
}

} // namespace Irufemi