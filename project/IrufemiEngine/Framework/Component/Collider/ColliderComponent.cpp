#include "Framework/Component/Collider/ColliderComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Physics/CollisionManager.h"

namespace Irufemi {

ColliderComponent::~ColliderComponent() {
    OnDestroy();
}

void ColliderComponent::RegisterToCollisionManager() {
    // 二重登録を防ぎつつ物理マネージャへ自身を登録
    if (!isRegistered_ && collisionManager_) {
        collisionManager_->RegisterCollider(this);
        isRegistered_ = true;
    }
}

void ColliderComponent::UnregisterFromCollisionManager() {
    // 登録済みの場合のみ物理マネージャから解除
    if (isRegistered_ && collisionManager_) {
        collisionManager_->UnregisterCollider(this);
        isRegistered_ = false;
    }
}

void ColliderComponent::Start() {
    // 有効なシーンに所属している実体のみ登録
    if (gameObject_ && gameObject_->GetScene() && gameObject_->GetIsActive()) {
        RegisterToCollisionManager();
    }
}

void ColliderComponent::OnDestroy() {
    UnregisterFromCollisionManager();
}

void ColliderComponent::OnEnable() {
    // シーンに正式に追加されている実体のみ物理マネージャに登録（テンプレート等の誤登録を防止）
    if (gameObject_ && gameObject_->GetScene()) {
        RegisterToCollisionManager();
    }
}

void ColliderComponent::OnDisable() {
    UnregisterFromCollisionManager();
}

void ColliderComponent::OnSetScene(BaseScene* scene) {
    // 所属シーンの変更に合わせて、アクティブ時のみ物理マネージャへの登録状態を同期
    if (gameObject_) {
        if (scene && gameObject_->GetIsActive()) {
            RegisterToCollisionManager();
        } else if (!scene) {
            UnregisterFromCollisionManager();
        }
    }
}

void ColliderComponent::OnRegisterProperties() {
    // トリガー・静的フラグおよび各軸の押し戻しマスクをプロパティ登録
    RegisterProperty("Is Trigger", &isTrigger_);
    RegisterProperty("Is Static", &isStatic_);
    RegisterProperty("Pushback Mask X", &pushbackMask_.x);
    RegisterProperty("Pushback Mask Y", &pushbackMask_.y);
    RegisterProperty("Pushback Mask Z", &pushbackMask_.z);
}

nlohmann::json ColliderComponent::Serialize() {
    nlohmann::json j;
    j["isTrigger"] = isTrigger_;
    j["isStatic"] = isStatic_;
    j["layer"] = layer_;
    j["mask"] = mask_;
    j["pushbackMask"] = {pushbackMask_.x, pushbackMask_.y, pushbackMask_.z};
    return j;
}

void ColliderComponent::Deserialize(const nlohmann::json& j) {
    // JSON に存在する物理フィルタ・挙動パラメータのみを選択的に復元
    if (j.contains("isTrigger")) {
        isTrigger_ = j["isTrigger"];
    }
    if (j.contains("isStatic")) {
        isStatic_ = j["isStatic"];
    }
    if (j.contains("layer")) {
        layer_ = j["layer"];
    }
    if (j.contains("mask")) {
        mask_ = j["mask"];
    }
    if (j.contains("pushbackMask") && j["pushbackMask"].is_array() && j["pushbackMask"].size() == 3) {
        pushbackMask_.x = j["pushbackMask"][0];
        pushbackMask_.y = j["pushbackMask"][1];
        pushbackMask_.z = j["pushbackMask"][2];
    }
}

void ColliderComponent::CopyPropertiesFrom(const Component* other) {
    Component::CopyPropertiesFrom(other);
    // コライダー共通のレイヤー・マスク・デバッグ表示設定を複製
    if (const auto* otherCol = dynamic_cast<const ColliderComponent*>(other)) {
        layer_ = otherCol->layer_;
        mask_ = otherCol->mask_;
        isTrigger_ = otherCol->isTrigger_;
        isStatic_ = otherCol->isStatic_;
        pushbackMask_ = otherCol->pushbackMask_;
        debugCategory_ = otherCol->debugCategory_;
        debugCustomColor_ = otherCol->debugCustomColor_;
    }
}

} // namespace Irufemi
