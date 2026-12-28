#include "Framework/Component/Renderer/TextRendererComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/Utility/StringUtility.h"
#include "Physics/Collision/Collision.h"
#include "Core/Shape/Sphere.h"
#include "Core/Utility/Log.h"
#include "Core/System/IrufemiEngine.h"
#include <algorithm>
#include <iostream>

namespace Irufemi {

TextRendererComponent::TextRendererComponent() {}

TextRendererComponent::~TextRendererComponent() {}

void TextRendererComponent::Initialize() {
    OnAwake();
    OnSpawned();
}

void TextRendererComponent::OnAwake() {
    // Text 描画本体を生成し、フォント・描画・カメラの各マネージャを注入
    if (!textObj_) {
        textObj_ = std::make_unique<Text>();
        if (auto engine = GetEngine()) {
            textObj_->SetFontManagerInstance(engine->GetFontManager());
            textObj_->SetDrawManagerInstance(engine->GetDrawManager());
            textObj_->SetCameraManagerInstance(engine->GetCameraManager());
        }
    }
    // リフレクション変数との同期を確実に保証
    text_ = ConvertString(textU8_);
    alignment_ = static_cast<TextAlignment>(alignmentInt_);
    verticalAlignment_ = static_cast<TextVerticalAlignment>(verticalAlignmentInt_);
    lastTransformVersion_ = 0;

    textObj_->Initialize(fontId_);
    textObj_->SetText(text_);
    textObj_->SetBaseScale(baseScale_);
    textObj_->SetColor(color_);
    textObj_->SetLayer(layer_);
    textObj_->SetSortingOrder(sortingOrder_);
    textObj_->SetAlignment(alignment_);
    textObj_->SetVerticalAlignment(verticalAlignment_);
    // ロード画面中に生成を終わらせるため、初期化時に強制アップデート（非同期タスク待ち・頂点生成）
    textObj_->Update();
}

void TextRendererComponent::OnSpawned() {
    SyncRenderState();
}

void TextRendererComponent::SyncRenderState() {
    auto* transform = GetTransform();
    if (!transform || !textObj_) {
        return;
    }
    // Transformが変化したフレームのみワールド変換を抽出・適用（静止UIのCPU負荷を削減）
    const uint64_t currentVersion = transform->GetTransformVersion();
    if (currentVersion != lastTransformVersion_) {
        const auto& worldPos = transform->GetWorldPosition();
        const auto& worldRot = transform->GetWorldRotation();
        const auto& worldScale = transform->GetWorldScale();
        textObj_->SetPosition(worldPos.x, worldPos.y, worldPos.z);
        textObj_->SetRotation(worldRot.z); // 2DなのでZ軸回転
        textObj_->SetScale(worldScale.x, worldScale.y);
        lastTransformVersion_ = currentVersion;
    }
    textObj_->Update();
}

void TextRendererComponent::Update() {
    if (!GetTransform() || !textObj_) {
        return;
    }

    SyncRenderState();
}

void TextRendererComponent::Draw() {
    if (textObj_) {
        textObj_->Draw();
    }
}

bool TextRendererComponent::Raycast(const Irufemi::Ray& ray, float& outDistance) const {
    if (!gameObject_) {
        return false;
    }
    auto transform = GetTransform();
    if (!transform) {
        return false;
    }

    // 簡易的にBoundingSphereで判定
    Irufemi::Sphere sphere;
    sphere.center = transform->GetWorldPosition();
    float maxScale = (std::max)({transform->GetWorldScale().x, transform->GetWorldScale().y});
    // 文字列の長さに応じたバウンディングスフィア半径を概算
    sphere.radius = maxScale * baseScale_ * (text_.length() * 0.5f);

    return Irufemi::Collision::IsCollision(ray, sphere, outDistance);
}

void TextRendererComponent::SetText(const std::wstring& text) {
    text_ = text;
    textU8_ = ConvertString(text_);
    if (textObj_) {
        textObj_->SetText(text_);
    }
}

void TextRendererComponent::SetFontId(const std::string& fontId) {
    fontId_ = fontId;
    if (textObj_) {
        textObj_->SetFontId(fontId_);
    }
}

void TextRendererComponent::SetBaseScale(float baseScale) {
    baseScale_ = baseScale;
    if (textObj_) {
        textObj_->SetBaseScale(baseScale_);
    }
}

void TextRendererComponent::SetColor(const Irufemi::Vector4& color) {
    color_ = color;
    if (textObj_) {
        textObj_->SetColor(color_);
    }
}

void TextRendererComponent::SetLayer(Irufemi::UILayer layer) {
    layer_ = layer;
    isTopMost_ = (layer >= Irufemi::UILayer::SystemOverlay);
    if (textObj_) {
        textObj_->SetLayer(layer_);
    }
}

void TextRendererComponent::SetSortingOrder(int32_t order) {
    sortingOrder_ = order;
    if (textObj_) {
        textObj_->SetSortingOrder(sortingOrder_);
    }
}

void TextRendererComponent::SetTopMost(bool isTopMost) {
    SetLayer(isTopMost ? Irufemi::UILayer::SystemOverlay : Irufemi::UILayer::GameHUD);
}

void TextRendererComponent::SetAlignment(Irufemi::TextAlignment align) {
    alignment_ = align;
    alignmentInt_ = static_cast<int32_t>(align);
    if (textObj_) {
        textObj_->SetAlignment(alignment_);
    }
}

void TextRendererComponent::SetVerticalAlignment(Irufemi::TextVerticalAlignment vAlign) {
    verticalAlignment_ = vAlign;
    verticalAlignmentInt_ = static_cast<int32_t>(vAlign);
    if (textObj_) {
        textObj_->SetVerticalAlignment(verticalAlignment_);
    }
}

void TextRendererComponent::OnRegisterProperties() {
    // ワイド文字列や列挙型をインスペクタ編集用の UTF-8 / int32_t フィールドへ同期してから登録
    textU8_ = ConvertString(text_);
    alignmentInt_ = static_cast<int32_t>(alignment_);
    verticalAlignmentInt_ = static_cast<int32_t>(verticalAlignment_);

    RegisterProperty("text", &textU8_).OnChanged([this]() { SetText(ConvertString(textU8_)); });
    RegisterProperty("fontId", &fontId_).OnChanged([this]() { SetFontId(fontId_); });
    RegisterProperty("baseScale", &baseScale_).OnChanged([this]() { SetBaseScale(baseScale_); });
    RegisterProperty("color", &color_).OnChanged([this]() { SetColor(color_); });
    RegisterProperty("alignment", &alignmentInt_).OnChanged([this]() {
        SetAlignment(static_cast<TextAlignment>(alignmentInt_));
    });
    RegisterProperty("verticalAlignment", &verticalAlignmentInt_).OnChanged([this]() {
        SetVerticalAlignment(static_cast<TextVerticalAlignment>(verticalAlignmentInt_));
    });
    RegisterProperty("isTopMost", &isTopMost_).OnChanged([this]() { SetTopMost(isTopMost_); });
}

void TextRendererComponent::Deserialize(const nlohmann::json& j) {
    Component::Deserialize(j);

    // デシリアライズ直後に UTF-8文字列およびアライメント数値を型安全に即時同期
    text_ = ConvertString(textU8_);
    alignment_ = static_cast<TextAlignment>(alignmentInt_);
    verticalAlignment_ = static_cast<TextVerticalAlignment>(verticalAlignmentInt_);
    lastTransformVersion_ = 0;

    // 旧データで layer が未保存の場合は isTopMost フラグから UILayer を補完
    if (!j.contains("layer")) {
        layer_ = isTopMost_ ? Irufemi::UILayer::SystemOverlay : Irufemi::UILayer::GameHUD;
    }

    // 既に描画本体が生成済みなら復元した設定を一括反映
    if (textObj_) {
        textObj_->SetText(text_);
        textObj_->SetFontId(fontId_);
        textObj_->SetBaseScale(baseScale_);
        textObj_->SetColor(color_);
        textObj_->SetLayer(layer_);
        textObj_->SetSortingOrder(sortingOrder_);
        textObj_->SetAlignment(alignment_);
        textObj_->SetVerticalAlignment(verticalAlignment_);
    }
}

} // namespace Irufemi
