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

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 生成時の初期セットアップを行う
    void OnAwake() override;
    /// @brief 開始時にハンドルオブジェクト解決と位置同期を行う
    void Start() override;
    /// @brief 毎フレームのドラッグ入力・ハンドル同期処理を行う
    void Update() override;
    /// @brief 無効化時にドラッグ状態を解除する
    void OnDisable() override;

    /**
     * @brief ポーズ中（TimeScale == 0.0f）もUIスライダー入力を処理する
     * @return 常に true
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "SliderComponent";
    }
    /// @brief インスペクター編集用プロパティを登録する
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
     * @brief スライダー自身のマウスドラッグ自律入力を有効/無効にする
     * @param[in] interactive 有効にする場合は true（外部シーン側で一括制御する場合は false）
     */
    void SetInteractive(bool interactive) {
        isInteractive_ = interactive;
        if (!isInteractive_) {
            isDragging_ = false;
        }
    }

    /**
     * @brief スライダー自身のマウスドラッグ自律入力が有効かどうかを取得する
     */
    bool IsInteractive() const {
        return isInteractive_;
    }

    /**
     * @brief 指定したUI X座標からスライダーの正規化値(0.0〜1.0)を算出します
     * @param[in] posX UI空間のX座標
     * @return 0.0〜1.0 にクランプされたスライダー値
     */
    float CalculateValueFromPosition(float posX) const;

private:
    /// @brief 現在の value_ に応じてハンドル（ツマミ）の座標を更新する
    void UpdateHandlePosition();
    /// @brief handleObjectID_ からハンドル用 GameObject を解決してキャッシュする
    void ResolveHandleObject();

    SpriteRendererComponent* backgroundSprite_ = nullptr;
    std::weak_ptr<GameObject> handleObject_;

    uint64_t handleObjectID_ = 0;              // Prefabからの復元用
    float value_ = 1.0f;                       // 0.0 ~ 1.0 の割合
    bool isDragging_ = false;                  // ドラッグ中か
    bool isInteractive_ = true;                // 自身でマウスドラッグを処理するか
    bool isHandleDirty_ = true;                // ハンドル位置の再同期が必要か
    Irufemi::Vector2 hitboxScale_{1.0f, 1.0f}; // 当たり判定のスケール

    std::function<void(float)> onValueChangedCallback_;
};

} // namespace Irufemi
