#pragma once

#include "Framework/Component/Component.h"
#include <cstdint>
#include "RHI/DirectX12/ConstantBuffer.h"
#include "Core/Math/Vector4.h"
#include <d3d12.h>
#include <array>
#include <string>

/**
 * @class TitleCosmicNebulaComponent
 * @brief タイトル画面用 神秘的な深宇宙星雲（Cosmic Nebula）背景レンダラーコンポーネント
 * @details 漆黒の深宇宙に広がるエメラルド〜シアン〜パープルの有機的星雲ガスと重力渦、
 *          瞬く星屑を最奥深度(Z=1.0)全画面パスで描画します。
 */
class TitleCosmicNebulaComponent : public Irufemi::Component {
public: // 定数バッファ構造体 (HLSL: register b6 / RootSlot::Special)
    /**
     * @struct CosmicNebulaParams
     * @brief タイトル背景星雲シェーダー用定数バッファ構造体（HLSL register b6 対応）
     */
    struct alignas(256) CosmicNebulaParams {
        float pulseIntensity = 0.0f;                        //!< 出撃・決定パルス [0.0 - 1.0]
        float time = 0.0f;                                  //!< 経過時間
        float swirlStrength = 0.65f;                        //!< 渦の回転強度
        float density = 1.0f;                               //!< 星雲濃度
        Irufemi::Vector4 centerUV{0.5f, 0.42f, 0.0f, 0.0f}; //!< 重力渦の中心UV (xy: 中心, zw: パララックスオフセット)
        Irufemi::Vector4 mouseUV{0.5f, 0.5f, 0.0f, 0.0f}; //!< マウスカーソル (xy: 正規化UV, z: スピード/強度, w: 予備)
        Irufemi::Vector4 trailPoints[8]{};                //!< 過去の軌跡点 (xy: UV座標, z: 強度・減衰率 [0-1], w: 予備)
        float pad[20]{};                                  //!< 256バイトアライメントパディング (208 - 128 = 80 bytes)
    };

    static_assert(sizeof(CosmicNebulaParams) % 256 == 0, "CosmicNebulaParams must be 256-byte aligned.");

public: // メンバ関数
    /// @brief コンストラクタ・デストラクタ
    TitleCosmicNebulaComponent() = default;
    ~TitleCosmicNebulaComponent() override;

    /// @brief 星雲描画用の定数バッファと初期パラメータを初期化する
    void Initialize() override;
    /// @brief 毎フレームの時間経過・パルス減衰・マウス軌跡流体場を更新する
    void Update() override;
    /// @brief 最奥深度パスとして深宇宙星雲を全画面描画する
    void Draw() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "TitleCosmicNebulaComponent";
    }

    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /**
     * @brief GAME START 決定時の重力光彩パルスを発火する
     * @param[in] power パルス強度
     */
    void TriggerPulse(float power = 1.0f);

    /**
     * @brief 自機突入・特異点インプロージョン（事象の地平線膨張・求心吸引）の進行度を設定する
     * @param[in] progress 進行度 [0.0 - 1.0]
     */
    void SetCollapseProgress(float progress) {
        collapseProgress_ = progress;
    }

    /**
     * @brief 自機が正面の重力の壁に突入・激突した際の超巨大重力波・流体大波紋を発火する
     * @param[in] centerUV 激突中心UV
     * @param[in] power 衝撃波強度
     */
    void TriggerWallImpactShockwave(const Irufemi::Vector2& centerUV = {0.5f, 0.42f}, float power = 1.0f);

    /**
     * @brief 渦の回転強度倍率を設定する
     * @param[in] multiplier 回転倍率
     */
    void SetSwirlMultiplier(float multiplier) {
        swirlMultiplier_ = multiplier;
    }

private:
    /// @brief 星雲シェーダー用の256バイト整列定数バッファを生成する
    void CreateConstantBuffer();

private: // メンバ変数
    Irufemi::ConstantBuffer<CosmicNebulaParams> constantBuffer_;
    CosmicNebulaParams params_{};

    float totalTime_ = 0.0f;
    float pulseTimer_ = 0.0f;
    bool isPulseActive_ = false;
    float pulsePower_ = 1.0f;

    // 自機突入時の特異点インプロージョン制御
    float collapseProgress_ = 0.0f;
    float swirlMultiplier_ = 1.0f;

    // マウスカーソル追従・曲線トレイル流体場用
    struct TrailNode {
        Irufemi::Vector2 uv{0.5f, 0.5f};
        float life = 0.0f;
    };
    static constexpr size_t kMaxTrailPoints = 8;
    std::array<TrailNode, kMaxTrailPoints> trailHistory_{};
    Irufemi::Vector2 lastSpawnUV_{0.5f, 0.5f};

    Irufemi::Vector2 smoothedMousePos_{640.0f, 360.0f}; //!< スムーズ補間済みマウス位置
    Irufemi::Vector2 smoothedMouseUV_{0.5f, 0.5f};      //!< スムーズ補間済み正規化UV
    Irufemi::Vector2 prevRawMouseUV_{0.5f, 0.5f};       //!< 前フレームのマウスUV
    Irufemi::Vector2 smoothedVelocity_{0.0f, 0.0f};     //!< 平滑化されたマウス移動速度ベクトル
    int32_t initialSnapFrames_ =
        5; //!< 起動直後およびシーン開始直後のワープ外力を完全に防止する初期スナップフレームカウンタ
};
