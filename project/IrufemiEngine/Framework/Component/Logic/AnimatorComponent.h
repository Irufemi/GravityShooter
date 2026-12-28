#pragma once

#include "Framework/Component/Component.h"
#include "Resource/Model/Animator.h"
#include "Resource/Model/Data/BoneMask.h"
#include <memory>
#include <string>

namespace Irufemi {

/**
 * @class AnimatorComponent
 * @brief エディタ対応のアニメーション制御コンポーネント。
 * 同じ GameObject 内の SkinnedMeshRendererComponent を探し、ポーズを流し込みます。
 */
class AnimatorComponent : public Component {
public:
    AnimatorComponent();
    ~AnimatorComponent() override;

    /**
     * @brief Initialize を実行する。
     */
    void Initialize() override;
    /**
     * @brief シーン参加時にAnimatorの初期化を行います
     */
    void OnSpawned() override;
    /**
     * @brief Start を実行する。
     */
    void Start() override;
    /**
     * @brief Update を実行する。
     */
    void Update() override;
    /**
     * @brief OnDestroy を実行する。
     */
    void OnDestroy() override;
    /**
     * @brief シーン開始前（WarmUpRenderState）に現在時刻の初期ポーズを評価し、SkinnedMeshRenderer へ反映する
     */
    void SyncRenderState() override;

    /**
     * @brief OnRegisterProperties を実行する。
     */
    void OnRegisterProperties() override;

    /**
     * @brief Play を実行する。
     */
    void Play(const std::string& animationName, bool loop = true, float fadeDuration = -1.0f);

    /**
     * @brief 特定レイヤーでアニメーションを再生する（Layer 0はベースレイヤー）
     * @param[in] layerIndex レイヤー番号
     * @param[in] animationName アニメーションファイル名
     * @param[in] loop ループ再生するか
     * @param[in] fadeDuration フェード時間（-1.0fの場合はデフォルト値）
     * @param[in] startTime 再生開始時刻（秒）
     * @param[in] playbackSpeed 再生速度倍率
     */
    void PlayLayer(uint32_t layerIndex, const std::string& animationName, bool loop = true, float fadeDuration = -1.0f,
                   float startTime = 0.0f, float playbackSpeed = 1.0f);

    /**
     * @brief 特定レイヤーのアニメーションを停止する
     * @param[in] layerIndex レイヤー番号
     * @param[in] fadeDuration フェードアウト時間
     */
    void StopLayer(uint32_t layerIndex, float fadeDuration = 0.0f);

    /**
     * @brief 特定レイヤーのボーンマスクを設定する
     * @param[in] layerIndex レイヤー番号
     * @param[in] mask 適用するボーンマスク
     */
    void SetLayerMask(uint32_t layerIndex, const BoneMask& mask);

    /**
     * @brief 特定レイヤーの重み（0.0f〜1.0f）を設定する
     * @param[in] layerIndex レイヤー番号
     * @param[in] weight 重み
     */
    void SetLayerWeight(uint32_t layerIndex, float weight);

    /**
     * @brief 特定レイヤーの合成モード（Override / Additive）を設定する
     * @param[in] layerIndex レイヤー番号
     * @param[in] mode 合成モード
     */
    void SetLayerBlendMode(uint32_t layerIndex, Animator::LayerBlendMode mode);

    /**
     * @brief 特定レイヤーが再生中かどうかを取得する
     * @param[in] layerIndex レイヤー番号
     * @return 再生中なら true
     */
    [[nodiscard]] bool IsLayerPlaying(uint32_t layerIndex) const;

    /**
     * @brief 特定のボーンに動的なプロシージャル回転オフセットを加算する（Aim Offset / 前傾チルト用）
     * @param[in] boneName 対象ボーン名（例: "mixamorig:Hips"）
     * @param[in] offsetRotation 加算する回転クォータニオン
     */
    void SetBoneRotationOffset(const std::string& boneName, const Quaternion& offsetRotation);

    /**
     * @brief 特定ボーンの回転オフセットを解除する
     * @param[in] boneName 解除するボーン名
     */
    void ClearBoneRotationOffset(const std::string& boneName);

    /**
     * @brief 全ボーンの回転オフセットを解除する
     */
    void ClearAllBoneRotationOffsets();

    /**
     * @brief デフォルトアニメーション再生時のルートボーン回転オフセット（オイラー角）を設定する
     * @param[in] rotOffset 回転オフセット
     */
    void SetDefaultAnimationOffsetRotation(const Vector3& rotOffset) {
        defaultAnimationOffsetRotation_ = rotOffset;
    }
    const Vector3& GetDefaultAnimationOffsetRotation() const {
        return defaultAnimationOffsetRotation_;
    }
    /// @brief デフォルトアニメーション名を取得する
    /// @return デフォルトアニメーション名
    const std::string& GetDefaultAnimation() const {
        return defaultAnimation_;
    }

    /**
     * @brief 特定アニメーション再生時のルートボーン回転オフセット（オイラー角）を設定する
     * @param[in] animName アニメーション名
     * @param[in] rotOffset 回転オフセット
     */
    void SetAnimationRotationOffset(const std::string& animName, const Vector3& rotOffset);
    Vector3 GetAnimationRotationOffset(const std::string& animName) const;

    /**
     * @brief ルートボーン名を設定する（デフォルト: "mixamorig:Hips"）
     * @param[in] boneName ルートボーン名
     */
    void SetRootBoneName(const std::string& boneName) {
        rootBoneName_ = boneName;
    }
    const std::string& GetRootBoneName() const {
        return rootBoneName_;
    }

    /// @brief コンポーネントの状態を JSON へシリアライズ／JSON からデシリアライズする
    nlohmann::json Serialize() override;
    void Deserialize(const nlohmann::json& j) override;

    /**
     * @brief ComponentName を取得する。
     * @return 取得された ComponentName
     */
    std::string GetComponentName() const override {
        return "AnimatorComponent";
    }

    /**
     * @brief RawAnimator を取得する。
     * @return 取得された RawAnimator
     */
    Irufemi::Animator* GetRawAnimator() {
        return animator_.get();
    }

    /**
     * @brief デフォルトのクロスフェード時間を設定する
     * @param[in] duration フェード時間（秒）
     */
    void SetDefaultFadeDuration(float duration) {
        defaultFadeDuration_ = duration;
    }
    /**
     * @brief デフォルトのクロスフェード時間を取得する
     * @return フェード時間（秒）
     */
    float GetDefaultFadeDuration() const {
        return defaultFadeDuration_;
    }

private:
    /// @brief 指定アニメーションに対応するクリップ回転オフセットを適用する
    /// @param[in] animationName 対象のアニメーション名
    void ApplyClipOffsetForAnimation(const std::string& animationName);

    std::unique_ptr<Irufemi::Animator> animator_;
    std::string defaultAnimation_ = "";
    std::string currentLoadedAnimation_ = "";
    bool isAnimationDirty_ = false;
    float playbackSpeed_ = 1.0f;
    bool applyRootMotion_ = false;
    float defaultFadeDuration_ = 0.2f;

    Vector3 defaultAnimationOffsetRotation_ = {0.0f, 0.0f, 0.0f};
    std::unordered_map<std::string, Vector3> animationRotationOffsets_;
    std::string rootBoneName_ = "mixamorig:Hips";

    std::weak_ptr<class SkinnedMeshRendererComponent> cachedRenderer_;
};

} // namespace Irufemi
