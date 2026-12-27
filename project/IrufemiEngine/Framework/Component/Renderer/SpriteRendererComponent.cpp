#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Resource/Texture/TextureManager.h"
#include "Core/System/IrufemiEngine.h"

namespace Irufemi {

SpriteRendererComponent::SpriteRendererComponent() {}
SpriteRendererComponent::~SpriteRendererComponent() {}

void SpriteRendererComponent::Initialize() {
    OnAwake();
    OnSpawned();
}

void SpriteRendererComponent::OnAwake() {
    if (!sprite_) {
        sprite_ = std::make_unique<Sprite>();
        if (auto engine = GetEngine()) {
            sprite_->SetTextureManagerInstance(engine->GetTextureManager());
            sprite_->SetDrawManagerInstance(engine->GetDrawManager());
            sprite_->SetCameraManagerInstance(engine->GetCameraManager());
        }
        sprite_->Initialize(texturePath_);

        // 初期設定
        sprite_->SetAnchor(anchor_.x, anchor_.y);
        sprite_->SetFlip(isFlipX_, isFlipY_);
        sprite_->SetLayer(layer_);
        sprite_->SetSortingOrder(sortingOrder_);
        sprite_->SetColor(color_);
        ApplyCustomRenderState();
    }

    // テクスチャサイズを取得して初期サイズに設定（Deserializeで既にサイズが設定されていない場合のみ）
    if (size_.x == 640.0f && size_.y == 360.0f) { // デフォルト値の場合は上書き
        size_.x = sprite_->GetSize().x;
        size_.y = sprite_->GetSize().y;
    } else if (size_.x == 0.0f && size_.y == 0.0f) {
        size_.x = sprite_->GetSize().x;
        size_.y = sprite_->GetSize().y;
    }
}

void SpriteRendererComponent::OnSpawned() {
    SyncRenderState();
}

void SpriteRendererComponent::SyncRenderState() {
    if (GetTransform() && sprite_) {
        // SpriteはZ位置も保持できるが基本は2D
        sprite_->SetPosition(GetTransform()->GetWorldPosition().x, GetTransform()->GetWorldPosition().y,
                             GetTransform()->GetWorldPosition().z);
        // Spriteの回転はZ軸のみ
        sprite_->SetRotation(GetTransform()->GetWorldRotation().z);

        // TransformのScaleは、SpriteのBaseサイズに対するスケーリングとして扱う
        sprite_->SetSize(size_.x * GetTransform()->GetWorldScale().x, size_.y * GetTransform()->GetWorldScale().y);
        sprite_->Update();
    }
}

void SpriteRendererComponent::Update() {
    SyncRenderState();
}

void SpriteRendererComponent::Draw() {
    if (sprite_) {
        sprite_->Draw(); // SyncBeforeDrawはSprite内で呼ばれる
    }
}

void SpriteRendererComponent::SetTexture(const std::string& texturePath) {
    texturePath_ = texturePath;
    if (sprite_) {
        sprite_->SetTexture(texturePath_);
        // テクスチャ変更に合わせてサイズを更新
        size_.x = sprite_->GetSize().x;
        size_.y = sprite_->GetSize().y;
    }
}

void SpriteRendererComponent::SetAnchor(const Irufemi::Vector2& anchor) {
    anchor_ = anchor;
    if (sprite_) {
        sprite_->SetAnchor(anchor_.x, anchor_.y);
    }
}

void SpriteRendererComponent::SetLayer(Irufemi::UILayer layer) {
    layer_ = layer;
    isTopMost_ = (layer >= Irufemi::UILayer::SystemOverlay);
    if (sprite_) {
        sprite_->SetLayer(layer_);
    }
}

void SpriteRendererComponent::SetSortingOrder(int32_t order) {
    sortingOrder_ = order;
    if (sprite_) {
        sprite_->SetSortingOrder(sortingOrder_);
    }
}

void SpriteRendererComponent::SetTopMost(bool isTopMost) {
    SetLayer(isTopMost ? Irufemi::UILayer::SystemOverlay : Irufemi::UILayer::GameHUD);
}

void SpriteRendererComponent::SetFlipX(bool isFlipX) {
    isFlipX_ = isFlipX;
    if (sprite_) {
        sprite_->SetFlip(isFlipX_, isFlipY_);
    }
}

void SpriteRendererComponent::SetFlipY(bool isFlipY) {
    isFlipY_ = isFlipY;
    if (sprite_) {
        sprite_->SetFlip(isFlipX_, isFlipY_);
    }
}

void SpriteRendererComponent::SetBaseSize(const Irufemi::Vector2& size) {
    size_ = size;
}

void SpriteRendererComponent::SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend,
                                           PSOManager::DepthWrite depth, PSOManager::CullMode cull) {
    customPSOName_ = psoName;
    customBlend_ = blend;
    customDepth_ = depth;
    customCull_ = cull;
    ApplyCustomRenderState();
}

void SpriteRendererComponent::ClearCustomPSO() {
    customPSOName_.clear();
    ApplyCustomRenderState();
}

void SpriteRendererComponent::SetCustomCBVAddress(D3D12_GPU_VIRTUAL_ADDRESS addr) {
    customCBVAddress_ = addr;
    if (sprite_) {
        sprite_->SetCustomCBVAddress(addr);
    }
}

void SpriteRendererComponent::ApplyCustomRenderState() {
    if (!sprite_) {
        return;
    }
    if (!customPSOName_.empty()) {
        sprite_->SetCustomPSO(customPSOName_, customBlend_, customDepth_, customCull_);
    } else {
        sprite_->ClearCustomPSO();
    }
    sprite_->SetCustomCBVAddress(customCBVAddress_);
}

nlohmann::json SpriteRendererComponent::Serialize() {
    nlohmann::json j;
    j["texturePath"] = texturePath_;
    j["isTopMost"] = isTopMost_;
    j["layer"] = static_cast<int32_t>(layer_);
    j["sortingOrder"] = sortingOrder_;
    j["isFlipX"] = isFlipX_;
    j["isFlipY"] = isFlipY_;
    j["anchor"] = nlohmann::json::array({anchor_.x, anchor_.y});
    j["size"] = nlohmann::json::array({size_.x, size_.y});
    j["color"] = nlohmann::json::array({color_.x, color_.y, color_.z, color_.w});
    return j;
}

void SpriteRendererComponent::Deserialize(const nlohmann::json& j) {
    if (j.contains("texturePath") && j["texturePath"].is_string()) {
        SetTexture(j["texturePath"].get<std::string>());
    }
    if (j.contains("isTopMost") && j["isTopMost"].is_boolean()) {
        isTopMost_ = j["isTopMost"].get<bool>();
    }
    if (j.contains("layer") && j["layer"].is_number_integer()) {
        layer_ = static_cast<Irufemi::UILayer>(j["layer"].get<int32_t>());
        isTopMost_ = (layer_ >= Irufemi::UILayer::SystemOverlay);
    } else {
        layer_ = isTopMost_ ? Irufemi::UILayer::SystemOverlay : Irufemi::UILayer::GameHUD;
    }
    if (j.contains("sortingOrder") && j["sortingOrder"].is_number_integer()) {
        sortingOrder_ = j["sortingOrder"].get<int32_t>();
    }
    if (j.contains("isFlipX") && j["isFlipX"].is_boolean()) {
        isFlipX_ = j["isFlipX"].get<bool>();
    }
    if (j.contains("isFlipY") && j["isFlipY"].is_boolean()) {
        isFlipY_ = j["isFlipY"].get<bool>();
    }
    if (j.contains("anchor") && j["anchor"].is_array() && j["anchor"].size() == 2 && j["anchor"][0].is_number() &&
        j["anchor"][1].is_number()) {
        anchor_.x = j["anchor"][0].get<float>();
        anchor_.y = j["anchor"][1].get<float>();
    }
    if (j.contains("size") && j["size"].is_array() && j["size"].size() == 2 && j["size"][0].is_number() &&
        j["size"][1].is_number()) {
        size_.x = j["size"][0].get<float>();
        size_.y = j["size"][1].get<float>();
    }
    if (j.contains("color") && j["color"].is_array() && j["color"].size() == 4 && j["color"][0].is_number() &&
        j["color"][1].is_number() && j["color"][2].is_number() && j["color"][3].is_number()) {
        color_.x = j["color"][0].get<float>();
        color_.y = j["color"][1].get<float>();
        color_.z = j["color"][2].get<float>();
        color_.w = j["color"][3].get<float>();
    }

    // 反映
    if (sprite_) {
        sprite_->SetAnchor(anchor_.x, anchor_.y);
        sprite_->SetFlip(isFlipX_, isFlipY_);
        sprite_->SetLayer(layer_);
        sprite_->SetSortingOrder(sortingOrder_);
        sprite_->SetColor(color_);
        // サイズの反映はUpdateでscaleを考慮して行われるが、ベースサイズとして保持
    }
}

} // namespace Irufemi
