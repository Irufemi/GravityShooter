#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Renderer/PostProcess/PostProcessHandle.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include <memory>
#include <string>

class PlayerHealthComponent;
class IPlayerDeathState;
namespace Irufemi {
class AnimatorComponent;
class BaseModel;
class CameraShakeComponent;
class ScreenEffectComponent;
} // namespace Irufemi

/**
 * @class PlayerDamageVisualizerComponent
 * @brief プレイヤーの被弾演出（モデル点滅、カメラシェイク、画面エフェクト）および死亡演出を担うコンポーネント
 */
class PlayerDamageVisualizerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    PlayerDamageVisualizerComponent();
    ~PlayerDamageVisualizerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にヘルスイベント購読と各種参照キャッシュを行う
    void Start() override;
    /// @brief 毎フレームの被弾点滅・のけぞり・死亡シーケンスを更新する
    void Update() override;
    /// @brief 破棄時にリスナー解除と演出リソースの解放を行う
    void OnDestroy() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "PlayerDamageVisualizerComponent";
    }

    /**
     * @brief 被弾時の点滅演出を開始する
     */
    void TriggerDamageFlash();

    /**
     * @brief 被弾点滅演出・画面エフェクトを即座に停止し、モデル色と画面を通常状態に復元する
     */
    void ResetVisuals();

    /**
     * @brief カメラシェイク演出を再生する
     */
    void TriggerCameraShake();

    /**
     * @brief 画面エフェクト（ポストエフェクト）を再生する
     */
    void TriggerScreenEffect();

    /**
     * @brief 被弾時のハイブリッドのけぞりリアクション（専用Additiveアニメ or プロシージャル3関節スプリング）を開始する
     */
    void TriggerHitReaction();

    /**
     * @brief 死亡時のモデル非表示演出を実行する
     */
    void TriggerDeathVisuals();

    /**
     * @brief 臨界突破した特異点がスーパーノヴァ大爆発を起こす
     */
    void TriggerSupernovaExplosion();

    /**
     * @brief ゲーム中のHUD（レティクル・照準等）を非表示化する
     */
    void HideInGameHUD();

    /// @brief 点滅間隔（秒）を取得・設定する
    float GetFlashInterval() const {
        return flashInterval_;
    }
    void SetFlashInterval(float interval) {
        flashInterval_ = interval;
    }

    /// @brief 点滅持続時間（秒）を取得・設定する
    float GetFlashDuration() const {
        return flashDuration_;
    }
    void SetFlashDuration(float duration) {
        flashDuration_ = duration;
    }

    /// @brief 点滅カラーを取得・設定する
    const Irufemi::Vector4& GetFlashColor() const {
        return flashColor_;
    }
    void SetFlashColor(const Irufemi::Vector4& color) {
        flashColor_ = color;
    }

public:
    /**
     * @enum DeathSequencePhase
     * @brief 自機死亡シーケンスの明示的進行フェーズ
     */
    enum class DeathSequencePhase {
        None,           ///< 通常時（非死亡）
        Meltdown,       ///< 第1幕: 装甲破断・Voxel剥離・重力過熱暴走 (0.00s〜0.40s)
        BlackHole,      ///< 第2幕: 漆黒の事象の地平面出現・求心スワール超吸引 (0.40s〜1.00s)
        VacuumFreeze,   ///< 幕間: 臨界極小点での完全静寂 (1.00s〜1.06s)
        SupernovaBurst, ///< 第3幕: ガンマ線バースト閃光 & 超巨大GRAVITY DAZE色収差衝撃波 & Voxel結晶爆散 (1.06s〜1.80s)
        PlasmaAfterglow, ///< 第4幕: 宇宙の冷気と青白いプラズマ余韻を見届ける (1.80s〜2.50s)
        WhiteoutFade,    ///< リザルト接続フェード (2.50s〜3.00s)
        Completed        ///< シーケンス完了 (3.00s〜)
    };

    /**
     * @brief 死亡演出シーケンス完了時のコールバックを登録する
     */
    void SetOnDeathSequenceCompleted(std::function<void()> callback) {
        onDeathSequenceCompleted_ = std::move(callback);
    }

    /**
     * @brief 現在の死亡シーケンスフェーズを取得する
     */
    DeathSequencePhase GetDeathPhase() const;

    /**
     * @brief 死亡シーケンスのステートを遷移させる (State Pattern)
     */
    void ChangeDeathState(std::unique_ptr<IPlayerDeathState> newState);

    /**
     * @brief 死亡シーケンスのフェーズを明示的に遷移させる（互換用ファクトリ）
     */
    void SetDeathPhase(DeathSequencePhase newPhase);

    // --- State クラス向け各種アクセサ・操作メソッド ---
    /// @brief 撃墜時のワールド座標を取得する
    const Irufemi::Vector3& GetDeathWorldPos() const {
        return deathWorldPos_;
    }
    /// @brief 撃墜時のワールド回転を取得する
    const Irufemi::Vector3& GetDeathWorldRot() const {
        return deathWorldRot_;
    }
    /// @brief 収縮前の元スケールを取得する
    const Irufemi::Vector3& GetOriginalScale() const {
        return originalScale_;
    }
    /// @brief 撃墜前の元ローカル座標を取得する
    const Irufemi::Vector3& GetOriginalLocalPos() const {
        return originalLocalPos_;
    }
    /// @brief 撃墜地点のスクリーンUV座標を取得する
    const Irufemi::Vector2& GetDeathScreenUV() const {
        return deathScreenUV_;
    }

    /// @brief ブラックホールポストプロセスハンドルを設定・解放する
    void SetBlackHoleHandle(Irufemi::ScopedEffectHandle handle) {
        blackHoleHandle_ = std::move(handle);
    }
    void ReleaseBlackHoleHandle() {
        blackHoleHandle_.Release();
    }
    /// @brief 死亡フェード用ポストプロセスハンドルを設定する
    /// @param handle 所有権を移譲するエフェクトハンドル
    void SetDeathFadeHandle(Irufemi::ScopedEffectHandle handle) {
        deathFadeHandle_ = std::move(handle);
    }

    /// @brief 点滅中フラグを設定する
    /// @param flashing 点滅中なら true
    void SetIsFlashing(bool flashing) {
        isFlashing_ = flashing;
    }
    /// @brief 元カラーのキャッシュ済み状態を取得・設定する
    bool IsColorCached() const {
        return colorCached_;
    }
    void SetColorCached(bool cached) {
        colorCached_ = cached;
    }
    /// @brief 点滅復元用の元ベースカラーを設定する
    /// @param color 復元先のベースカラー
    void SetOriginalBaseColor(const Irufemi::Vector4& color) {
        originalBaseColor_ = color;
    }

    /// @brief 演出対象となる自機モデルを取得する
    /// @return 対象モデルのポインタ（未取得時は nullptr）
    Irufemi::BaseModel* GetTargetModel();
    /// @brief 登録済みの死亡演出完了コールバックを呼び出す
    void InvokeDeathCompletedCallback() {
        if (onDeathSequenceCompleted_) {
            onDeathSequenceCompleted_();
        }
    }

private:
    /**
     * @brief 死亡シーケンスのステートマシンを更新する
     * @param[in] dtReal 実時間デルタタイム
     */
    void UpdateDeathSequence(float dtReal);

    /**
     * @brief ワールド座標を現在のカメラからスクリーンUV座標 (0.0〜1.0) へ動的投影する
     * @param[in] worldPos 投影対象のワールド座標
     * @return スクリーンUV座標
     */
    Irufemi::Vector2 CalculateWorldScreenUV(const Irufemi::Vector3& worldPos);

    /**
     * @brief 画面内の敵オブジェクトのアウトライン（Irufemi::EffectMaskComponent）を消去する
     */
    void ClearEnemyOutlines();

    /**
     * @brief アタッチされたレンダラーからボクセル爆散用モデルパスを動的に解決する
     */
    void ResolveVoxelModelPath();

    /**
     * @brief プロシージャル多関節スプリングのけぞり演出を更新する（GetGameDeltaTime基準）
     * @param[in] dtGame ゲーム内デルタタイム
     */
    void UpdateHitReaction(float dtGame);

    /**
     * @brief プロシージャルのけぞり用ボーンオフセット（Spine1/Spine2/Neck）を安全に解除する
     */
    void ClearHitReactionOffsets();

private:
    /// @brief 自機のヘルスコンポーネントを安全に取得する（ダングリング防止のため生ポインタをキャッシュしない）
    PlayerHealthComponent* ResolveHealthComponent() const;

    /// @brief 登録済みの被弾・死亡イベントリスナーを安全に解除する
    void UnregisterHealthListeners();

    uint32_t damageTakenListenerId_ = 0; ///< 被弾イベントリスナー解除用ID
    uint32_t playerDiedListenerId_ = 0;  ///< 死亡イベントリスナー解除用ID

    // 点滅演出パラメータ
    float flashTimer_ = 0.0f;
    float flashDuration_ = 1.0f;
    float flashRemaining_ = 0.0f;
    float flashInterval_ = 0.05f;
    bool isFlashing_ = false;

    Irufemi::Vector4 flashColor_ = {1.0f, 0.0f, 0.0f, 1.0f};        ///< 点滅カラー
    Irufemi::Vector4 originalBaseColor_ = {1.0f, 1.0f, 1.0f, 1.0f}; ///< 元のモデルカラー
    bool colorCached_ = false;

    // カメラシェイクパラメータ
    float shakeIntensity_ = 1.0f;
    int32_t shakeFrames_ = 30;
    float shakeFrequency_ = 20.0f;

    // キャッシュ参照
    std::weak_ptr<Irufemi::GameObject> mainCameraObj_;
    Irufemi::CameraShakeComponent* cameraShakeComp_ = nullptr;
    Irufemi::ScreenEffectComponent* screenEffectComp_ = nullptr;
    Irufemi::AnimatorComponent* animatorComp_ = nullptr;
    Irufemi::BaseModel* cachedTargetModel_ = nullptr;

    // --- 動的Voxel爆散モデル＆ハイブリッド被弾リアクション ---
    std::string voxelModelPath_;      ///< 現在の描画レンダラーから動的解決したVoxel爆散モデルパス
    std::string hitReactionAnimPath_; ///< 専用被弾Additiveアニメパス（空文字時はプロシージャル3関節スプリング）
    bool isHitReactionLayerInitialized_ = false; ///< Layer 2（Additive + 上半身マスク）初期化済みフラグ
    bool isHitRecoiling_ = false;                ///< プロシージャル3関節のけぞり実行中フラグ
    float hitRecoilTimer_ = 0.0f;                ///< のけぞり経過時間（秒）
    float hitRecoilSideSign_ = 1.0f;             ///< ランダム横ブレ係数 (-1.0〜1.0)

    // --- 死亡シーケンス・ステートマシン（SSOT & State Pattern） ---
    std::unique_ptr<IPlayerDeathState> currentDeathState_ = nullptr; ///< 現在の具象状態インスタンス
    DeathSequencePhase phase_ = DeathSequencePhase::None;            ///< 現在の進行フェーズ (互換用キャッシュ)
    float phaseTimer_ = 0.0f;                                        ///< 現在フェーズの経過タイマー（秒）
    Irufemi::Vector3 originalScale_{1.0f, 1.0f, 1.0f};               ///< 収縮前の自機スケール
    Irufemi::Vector3 originalLocalPos_{0.0f, 0.0f, 0.0f};            ///< 撃墜前の自機ローカル座標
    Irufemi::Vector2 deathScreenUV_{0.5f, 0.5f};                     ///< 自機のスクリーンUV
    Irufemi::Vector3 deathWorldPos_{0.0f, 0.0f, 0.0f};               ///< 自機の撃墜ワールド座標
    Irufemi::Vector3 deathWorldRot_{0.0f, 0.0f, 0.0f};               ///< 自機の撃墜ワールド回転
    Irufemi::Quaternion deathWorldRotQuat_{0.0f, 0.0f, 0.0f, 1.0f};  ///< 自機の撃墜ワールド回転クォータニオン
    std::function<void()> onDeathSequenceCompleted_;                 ///< 演出完了コールバック

    // --- 死亡シーケンス・RAIIエフェクト寿命管理 ---
    Irufemi::ScopedEffectHandle blackHoleHandle_;
    Irufemi::ScopedEffectHandle deathFadeHandle_;
};
