#pragma once
#include "Framework/Component/Component.h"
#include <string>
#include <functional>
#include <memory>
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector4.h"

namespace Irufemi {

class SpriteRendererComponent;
class GameObject;

/**
 * @class SliderComponent
 * @brief マウスドラッグで数値を変更できるスライダーUIコンポーネント
 */
class SliderComponent : public Component {
public:
    SliderComponent() = default;
    ~SliderComponent() override = default;

    void Initialize() override;
    void OnAwake() override;
    void Start() override;
    void Update() override;
    void OnDisable() override;

    /**
     * @brief ポーズ中（TimeScale == 0.0f）もUIスライダー入力を処理する
     * @return 常に true
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    std::string GetComponentName() const override {
        return "SliderComponent";
    }
    void OnRegisterProperties() override;

    /**
     * @brief スライダーの現在値 (0.0 ~ 1.0) を取得
     */
    float GetValue() const {
        return value_;
    }

    /**
     * @brief スライダーの現在値 (0.0 ~ 1.0) を設定し、UIのツマミ位置も同期する
     */
    void SetValue(float value);

    /**
     * @brief 値が変更されたときに呼ばれるコールバックを設定
     */
    void SetOnValueChangedCallback(std::function<void(float)> callback) {
        onValueChangedCallback_ = std::move(callback);
    }

    /**
     * @brief ハンドル（ツマミ）となるGameObjectのIDを設定
     */
    void SetHandleObjectID(uint64_t id);

    /**
     * @brief 指定したUI座標がスライダーの当たり判定内にあるか判定
     */
    bool CheckBounds(const Irufemi::Vector2& mousePos);

    /**
     * @brief 指定したUI X座標からスライダーの正規化値(0.0〜1.0)を算出します
     * @param[in] posX UI空間のX座標
     * @return 0.0〜1.0 にクランプされたスライダー値
     */
    float CalculateValueFromPosition(float posX) const;

private:
    void UpdateHandlePosition();
    void ResolveHandleObject();

    SpriteRendererComponent* backgroundSprite_ = nullptr;
    std::weak_ptr<GameObject> handleObject_;

    uint64_t handleObjectID_ = 0;              // Prefabからの復元用
    float value_ = 1.0f;                       // 0.0 ~ 1.0 の割合
    bool isDragging_ = false;                  // ドラッグ中か
    Irufemi::Vector2 hitboxScale_{1.0f, 1.0f}; // 当たり判定のスケール

    std::function<void(float)> onValueChangedCallback_;
};

} // namespace Irufemi
