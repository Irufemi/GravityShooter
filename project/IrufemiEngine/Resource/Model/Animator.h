#pragma once

#include <string>
#include <memory>
#include <vector>
#include <unordered_map>
#include "Resource/Model/Data/Animation.h"
#include "Resource/Model/Data/SkeletonPose.h"
#include "Resource/Model/Data/BoneMask.h"

namespace Irufemi {

class IrufemiEngine;
struct SkeletonData;

/**
 * @class Animator
 * @brief GameObjectに依存せず、アニメーションの再生とポーズの計算を行う純粋なロジッククラス。
 * AnimatedMeshObject 等に適用するポーズ（SkeletonPose）を更新します。
 */
class Animator {
public:
    Animator();
    ~Animator();

    /**
     * @brief Initialize を実行する。
     */
    void Initialize(IrufemiEngine* engine);

    /// @brief アニメーションをロードして再生する
    void Play(const std::string& filename, bool loop = true, float fadeDuration = 0.0f);

    using LayerIndex = uint32_t;
    static constexpr LayerIndex kMaxLayers = 16; ///< レイヤー数の上限（過大 resize 防止）

    /**
     * @enum LayerBlendMode
     * @brief レイヤー合成方式（Override: 上書き / Additive: 基準姿勢からの差分加算）
     */
    enum class LayerBlendMode {
        Override, ///< ベース姿勢に対して指定ウェイトで上書き補間（標準）
        Additive  ///< 対象アニメーションの基準時刻(t=0)との差分をベース姿勢へ加算合成
    };

    /**
     * @brief 特定レイヤーでアニメーションを再生する（Layer 0はベースレイヤー）
     * @param[in] layerIndex レイヤー番号（1以上はオーバーレイレイヤー）
     * @param[in] filename アニメーションファイル名
     * @param[in] loop ループ再生するか
     * @param[in] fadeDuration フェード時間
     * @param[in] startTime 再生開始時刻（秒）
     * @param[in] playbackSpeed 再生速度倍率
     */
    void PlayLayer(LayerIndex layerIndex, const std::string& filename, bool loop = true, float fadeDuration = 0.2f,
                   float startTime = 0.0f, float playbackSpeed = 1.0f);

    /**
     * @brief 特定レイヤーのアニメーションを停止する
     * @param[in] layerIndex レイヤー番号
     * @param[in] fadeDuration フェードアウト時間（0.0fで即時停止）
     */
    void StopLayer(LayerIndex layerIndex, float fadeDuration = 0.0f);

    /**
     * @brief 特定レイヤーのボーンマスクを設定する
     * @param[in] layerIndex レイヤー番号
     * @param[in] mask 適用するボーンマスク
     */
    void SetLayerMask(LayerIndex layerIndex, const BoneMask& mask);

    /**
     * @brief 特定レイヤーのブレンド重みを設定する
     * @param[in] layerIndex レイヤー番号
     * @param[in] weight レイヤー全体の重み (0.0f ~ 1.0f)
     */
    void SetLayerWeight(LayerIndex layerIndex, float weight);

    /**
     * @brief 特定レイヤーの合成モード（Override / Additive）を設定する
     * @param[in] layerIndex レイヤー番号
     * @param[in] mode 合成モード
     */
    void SetLayerBlendMode(LayerIndex layerIndex, LayerBlendMode mode);

    /**
     * @brief 特定レイヤーの合成モードを取得する
     * @param[in] layerIndex レイヤー番号
     * @return 現在の合成モード
     */
    [[nodiscard]] LayerBlendMode GetLayerBlendMode(LayerIndex layerIndex) const;

    /**
     * @brief 特定レイヤーが再生中かどうかを取得する
     * @param[in] layerIndex レイヤー番号
     * @return 再生中なら true
     */
    [[nodiscard]] bool IsLayerPlaying(LayerIndex layerIndex) const;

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

    /// @brief 時間を進めて指定されたポーズを更新する
    void Update(SkeletonPose& targetPose);

    /**
     * @brief 時間を進めずに（dt = 0）現在時刻のアニメーション姿勢・レイヤー・ボーンオフセットを評価する
     * @details シーン開始前の WarmUpRenderState() / SyncRenderState() から呼び出し、T-POSE 描画を防ぎます。
     * @param[in,out] targetPose 評価結果を書き込む SkeletonPose
     */
    void EvaluatePose(SkeletonPose& targetPose);

    /// @brief ルートモーション用の移動量（1フレーム間の差分）を取得する
    Vector3 GetDeltaRootTranslation() const {
        return deltaRootTranslation_;
    }
    /**
     * @brief DeltaRootRotation を取得する。
     * @return 取得された DeltaRootRotation
     */
    Quaternion GetDeltaRootRotation() const {
        return deltaRootRotation_;
    }

    /// @brief デバッグ用UI
    void Debug(const char* objName = " ");

    /**
     * @brief PlaybackSpeed を設定する。
     * @param[in] speed 設定する PlaybackSpeed の値
     */
    void SetPlaybackSpeed(float speed) {
        playbackSpeed_ = speed;
    }
    /**
     * @brief PlaybackSpeed を取得する。
     * @return 取得された PlaybackSpeed
     */
    float GetPlaybackSpeed() const {
        return playbackSpeed_;
    }

    /**
     * @brief CurrentAnimation を取得する。
     * @return 取得された CurrentAnimation
     */
    const Animation* GetCurrentAnimation() const {
        return currentAnimation_.get();
    }

private:
    IrufemiEngine* engine_ = nullptr;

    // 現在のアニメーション
    std::shared_ptr<Animation> currentAnimation_;
    std::string currentAnimationName_;
    float animationTime_ = 0.0f;
    float playbackSpeed_ = 1.0f;
    bool isLooping_ = true;

    // ブレンド（クロスフェード）用
    std::shared_ptr<Animation> previousAnimation_;
    std::string previousAnimationName_;
    float previousAnimationTime_ = 0.0f;
    float fadeTimer_ = 0.0f;
    float fadeDuration_ = 0.0f;
    bool isBlending_ = false;
    bool previousIsLooping_ = false;

    // ルートモーション用
    Vector3 deltaRootTranslation_ = {0.0f, 0.0f, 0.0f};
    Quaternion deltaRootRotation_ = {0.0f, 0.0f, 0.0f, 1.0f};

    // --- レイヤードブレンド管理 ---
    struct LayerState {
        std::shared_ptr<Animation> animation;
        std::string animationName;
        float time = 0.0f;
        float weight = 1.0f;
        float playbackSpeed = 1.0f;
        bool isLooping = true;
        bool isPlaying = false;
        BoneMask mask;
        LayerBlendMode blendMode = LayerBlendMode::Override;

        // レイヤー内クロスフェード用
        std::shared_ptr<Animation> previousAnimation;
        float previousTime = 0.0f;
        float fadeTimer = 0.0f;
        float fadeDuration = 0.0f;
        bool isBlending = false;
        bool previousIsLooping = false;
    };
    std::vector<LayerState> layers_;

    // --- プロシージャル・ボーンオフセット管理 ---
    std::unordered_map<std::string, Quaternion> boneRotationOffsets_;

    // ヘルパ
    /**
     * @brief 指定した経過時間（0.0f 許容）でベース・レイヤー・ボーンオフセットを評価する内部共通処理
     */
    void UpdateWithDeltaTime(SkeletonPose& targetPose, float rawDeltaTime);

    /**
     * @brief ExtractRootMotion を実行する。
     */
    void ExtractRootMotion(const Animation* anim, const SkeletonData* skeleton, float prevTime, float currTime,
                           Vector3& outDeltaTrans, Quaternion& outDeltaRot);
};

} // namespace Irufemi
