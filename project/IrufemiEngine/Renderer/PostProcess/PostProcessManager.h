#pragma once

#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include "Renderer/PostProcess/PostProcessParams.h"
#include "Renderer/PostProcess/PostProcessDefinitions.h"
#include <array>
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>

namespace Irufemi {
class IrufemiEngine;
class PostProcessRunner;
class RenderGraph;
class DirectXCommon;
class RenderTexture;
class BloomEffect;
class LightShaftsEffect;
class SeparableBlurEffect;
class KawaseBlurEffect;
class CombinedPostEffect;
class ScopedEffectHandle;

/**
 * @struct PostProcessModeInfo
 * @brief エフェクトのモードと優先順位の組
 */
struct PostProcessModeInfo {
    PostProcessMode mode;
    int32_t priority = 0; // 大きいほど後（手前）に描画される

    /// @brief 優先順位による比較演算子
    /// @param[in] other 比較対象
    /// @return 自身の優先度が低い場合 true
    bool operator<(const PostProcessModeInfo& other) const {
        return priority < other.priority;
    }
};

/**
 * @enum EffectLayer
 * @brief ポストプロセスの適用レイヤー（UIの前か後か）
 */
enum class EffectLayer {
    PreUI,  // 3Dシーンや背景にかかる（UIにはかからない）
    PostUI, // UIを含む画面全体にかかる
    All     // 全レイヤー対象（デフォルト引数・一括解除判定用）
};

/**
 * @class PostProcessManager
 * @brief ポストプロセスのスケジューリングとレンダーグラフ連携を統括するマネージャークラス
 * @details 一線級ゲームエンジンのステートレス・パイプライン設計に基づき、個別エフェクトの実装は IPostProcessEffect
 * 群へ完全委譲
 */
class PostProcessManager {
public:
    /// @brief コンストラクタ・デストラクタ
    PostProcessManager();
    ~PostProcessManager();

    using Mode = PostProcessMode;
    using Layer = EffectLayer;

    static constexpr int32_t kMaxKawaseIterations = 8;            // 最大ダウンサンプル回数
    static constexpr uint32_t kMaxPostProcessBufferEntries = 256; ///< 動的定数バッファの最大リング要素数

    /**
     * @struct PostProcessWorkspace
     * @brief ポストプロセスのピンポン描画・ブルーム抽出用の一時レンダーテクスチャ参照群
     */
    struct PostProcessWorkspace {
        Irufemi::RenderTexture* workTextures[2] = {nullptr, nullptr};
        Irufemi::RenderTexture* bloomExtract = nullptr;
        Irufemi::RenderTexture* bloomBlur = nullptr;
        Irufemi::RenderTexture* lsExtract = nullptr;
        Irufemi::RenderTexture* lsBlur = nullptr;
        Irufemi::RenderTexture* kawaseTextures[kMaxKawaseIterations] = {nullptr};
    };

    using CustomEffectParams = Irufemi::CustomEffectParams;
    static constexpr uint32_t kMaxCustomEffectParams = Irufemi::kMaxCustomEffectParams;

    using NoiseParams = Irufemi::NoiseParams;
    using VignetteParams = Irufemi::VignetteParams;
    using SmoothingParams = Irufemi::SmoothingParams;
    using GaussianParams = Irufemi::GaussianParams;
    using RadialBlurParams = Irufemi::RadialBlurParams;
    using OutlineParams = Irufemi::OutlineParams;
    using LuminanceOutlineParams = Irufemi::LuminanceOutlineParams;
    using PixelationParams = Irufemi::PixelationParams;
    using PointillismParams = Irufemi::PointillismParams;
    using DissolveParams = Irufemi::DissolveParams;
    using HSVParams = Irufemi::HSVParams;
    using ToneMappingParams = Irufemi::ToneMappingParams;
    using FadeParams = Irufemi::FadeParams;
    using SlideParams = Irufemi::SlideParams;
    using BloomParams = Irufemi::BloomParams;
    using GlitchParams = Irufemi::GlitchParams;
    using DualKawaseBlurParams = Irufemi::DualKawaseBlurParams;
    using PosterizationParams = Irufemi::PosterizationParams;
    using NightVisionParams = Irufemi::NightVisionParams;
    using KaleidoscopeParams = Irufemi::KaleidoscopeParams;
    using ChromaticAberrationParams = Irufemi::ChromaticAberrationParams;
    using DisplacementMapParams = Irufemi::DisplacementMapParams;
    using DirectionalBlurParams = Irufemi::DirectionalBlurParams;
    using HalftoneParams = Irufemi::HalftoneParams;
    using DepthOfFieldParams = Irufemi::DepthOfFieldParams;
    using LightShaftsParams = Irufemi::LightShaftsParams;
    using GravityDistortionParams = Irufemi::GravityDistortionParams;
    using BlackHoleSupernovaParams = Irufemi::BlackHoleSupernovaParams;
    using BandeDessineeOutlineParams = Irufemi::BandeDessineeOutlineParams;
    using LightningCataclysmParams = Irufemi::LightningCataclysmParams;
    using CombinedParams = Irufemi::CombinedParams;
    using BindlessParams = Irufemi::BindlessParams;

    /**
     * @brief ポストプロセスの初期化
     * @param engine エンジンポインタ
     * @param dxCommon DirectX基盤クラス
     * @param rtvFormat 最終的な出力先のRTVフォーマット
     */
    void Initialize(IrufemiEngine* engine, Irufemi::DirectXCommon* dxCommon, DXGI_FORMAT rtvFormat);

    /**
     * @brief 型安全なエフェクト取得インターフェース（エフェクトレジストリ）
     */
    template <typename T> T* GetEffect() const;

    /**
     * @brief フレーム描画開始処理（リングバッファオフセットのリセットおよびカスタムパラメータの同期）
     */
    void BeginFrame();

    /**
     * @brief ポストプロセスアウトライン（BandeDessinee / DepthBased / MaskBased）を一括ミュートする
     * @details
     * ボス撃破等のシネマティック演出において、自機や雑魚敵のアウトライン貫通を防ぐためのパイプラインマスター制御
     */
    void SetOutlineMuted(bool muted) {
        isOutlineMuted_ = muted;
    }

    /**
     * @brief ポストプロセスアウトラインが一括ミュートされているかを取得する
     */
    bool IsOutlineMuted() const {
        return isOutlineMuted_;
    }

    /**
     * @brief ポストプロセスの状態とパラメータをリセットする
     * @param layer リセット対象のレイヤー (PreUI / PostUI / All)
     */
    void Reset(Layer layer = Layer::All);

    /**
     * @brief 画面遷移演出（PostUIレイヤー）のエフェクトとパラメータのみを完全にリセットする
     */
    void ResetPostUI() {
        Reset(Layer::PostUI);
    }

    /**
     * @brief 時間経過に伴うアニメーション・演出の更新
     */
    void Update(float totalTime);

    /**
     * @brief カスタムエフェクトパラメータリストのクリア
     */
    void ClearCustomEffectParams() {}

    /**
     * @brief エンジンへの参照を取得
     */
    IrufemiEngine* GetEngine() const {
        return engine_;
    }

    /**
     * @brief DirectXCommonへの参照を取得
     */
    Irufemi::DirectXCommon* GetDxCommon() const {
        return dxCommon_;
    }

    /**
     * @brief RTVフォーマットを取得
     */
    DXGI_FORMAT GetRtvFormat() const {
        return rtvFormat_;
    }

    /**
     * @brief 有効なポストプロセスモードの一覧を取得する
     * @param layer 取得対象のレイヤー
     * @return モードのリスト
     */
    std::vector<Mode> GetActiveModes(Layer layer = Layer::PreUI) const;

    /**
     * @brief 指定したポストプロセスモードが有効かどうかを判定する
     * @param mode 判定するモード
     * @param layer 判定対象のレイヤー
     * @return 有効な場合は true、無効な場合は false
     */
    bool HasActiveMode(Mode mode, Layer layer = Layer::All) const;

    /**
     * @brief ポストプロセスモードを追加する
     * @param mode 追加するモード
     * @param layer 追加先のレイヤー
     * @param priority 描画優先度（大きいほど手前に描画される）
     */
    void AddActiveMode(Mode mode, Layer layer = Layer::PreUI, int32_t priority = 0);

    /**
     * @brief 指定したポストプロセスモードを解除する
     * @param mode 解除するモード
     * @param layer 解除対象のレイヤー（デフォルトはゲームプレイ用の PreUI。画面遷移等の PostUI を誤解除しない安全設計）
     */
    void RemoveActiveMode(Mode mode, Layer layer = Layer::PreUI);

    /**
     * @brief すべてのポストプロセスモードを解除する
     * @param layer 解除対象のレイヤー（デフォルトはゲームプレイ用の PreUI。画面遷移等の PostUI を誤解除しない安全設計）
     */
    void ClearActiveModes(Layer layer = Layer::PreUI);

    /**
     * @brief スコープまたはハンドルの寿命に合わせて自動解除されるRAIIエフェクトを発行する
     * @param mode 有効化するモード
     * @param layer 適用レイヤー（Layer::All 指定時は SSOT の DefaultLayer を自動適用）
     * @param priority 描画優先度
     * @return Irufemi::ScopedEffectHandle 所有権を持つRAIIハンドル
     */
    Irufemi::ScopedEffectHandle ActivateScoped(Mode mode, Layer layer = Layer::All, int32_t priority = 0);

    /**
     * @brief ポストプロセスモードの一覧を一括設定する
     * @param modes 設定するモードのリスト
     * @param layer 設定先のレイヤー
     */
    void SetActiveModes(const std::vector<Mode>& modes, Layer layer = Layer::PreUI);

    /**
     * @brief ペンディング状態のモード変更を描画用リストに反映する
     */
    void CommitPendingModes();

    /**
     * @brief そのエフェクトが深度バッファを必要とするかどうか
     */
    static bool UsesDepthBuffer(Mode mode) {
        return mode == Mode::DepthBasedOutline || mode == Mode::DepthOfField || mode == Mode::LightShafts ||
               mode == Mode::BandeDessineeOutline;
    }

    /**
     * @brief 指定したモードのパス実行形態（Inline / Separate / MultiPass）を取得する (SSOT)
     */
    static constexpr Irufemi::PostProcessPassType GetPassType(Mode mode) {
        switch (mode) {
#define IRUFEMI_GEN_PASSTYPE_CASE(ModeName, StructType, PassType, DefaultLayer, DisplayName)                           \
    case Mode::ModeName:                                                                                               \
        return Irufemi::PostProcessPassType::PassType;
            IRUFEMI_POSTPROCESS_EFFECT_LIST(IRUFEMI_GEN_PASSTYPE_CASE)
#undef IRUFEMI_GEN_PASSTYPE_CASE
        default:
            return Irufemi::PostProcessPassType::Inline;
        }
    }

    /**
     * @brief 指定したモードのデフォルトレイヤーを取得する (SSOT)
     */
    static constexpr Layer GetDefaultLayer(Mode mode) {
        switch (mode) {
#define IRUFEMI_GEN_LAYER_CASE(ModeName, StructType, PassType, DefaultLayer, DisplayName)                              \
    case Mode::ModeName:                                                                                               \
        return Layer::DefaultLayer;
            IRUFEMI_POSTPROCESS_EFFECT_LIST(IRUFEMI_GEN_LAYER_CASE)
#undef IRUFEMI_GEN_LAYER_CASE
        default:
            return Layer::PreUI;
        }
    }

    /**
     * @brief 指定したモードの表示名文字列を取得する (SSOT)
     */
    static const char* GetDisplayName(Mode mode) {
        switch (mode) {
#define IRUFEMI_GEN_NAME_CASE(ModeName, StructType, PassType, DefaultLayer, DisplayName)                               \
    case Mode::ModeName:                                                                                               \
        return DisplayName;
            IRUFEMI_POSTPROCESS_EFFECT_LIST(IRUFEMI_GEN_NAME_CASE)
#undef IRUFEMI_GEN_NAME_CASE
        default:
            return "Unknown";
        }
    }

    /**
     * @brief 描画実行（マルチパスおよび単一パス対応）
     */
    void Draw(ID3D12GraphicsCommandList* commandList, Irufemi::RenderTexture* srcTexture,
              D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle, Layer layer = Layer::PreUI, bool isBackBufferTarget = false,
              const D3D12_VIEWPORT* targetViewport = nullptr, const D3D12_RECT* targetScissor = nullptr);

    /**
     * @brief Bindlessテクスチャインデックス用定数バッファをリングから確保・書き込む
     * @param[in] mainTextureIndex メイン入力テクスチャのSRVインデックス
     * @param[in] extraTextureIndex 追加テクスチャ（ノイズ・深度等）のSRVインデックス
     * @param[in] maskTextureIndex マスクテクスチャのSRVインデックス
     * @return 確保された定数バッファのGPU仮想アドレス
     */
    D3D12_GPU_VIRTUAL_ADDRESS AllocateBindlessParams(uint32_t mainTextureIndex, uint32_t extraTextureIndex = 0,
                                                     uint32_t maskTextureIndex = 0);

    /// @brief オブジェクト固有のカスタムエフェクトパラメータを登録・解除する
    /// @param[in] objectId オブジェクト識別子
    /// @param[in] params 登録するカスタムパラメータ
    /// @return 割り当てられたスロット番号
    uint32_t RegisterCustomEffectParams(uint64_t objectId, const CustomEffectParams& params);
    uint32_t RegisterCustomEffectParams(const CustomEffectParams& params) {
        return RegisterCustomEffectParams(0, params);
    }
    void UnregisterCustomEffectParams(uint64_t objectId);

    /**
     * @struct CustomPostProcessPass
     * @brief アプリケーション側から任意のフルスクリーンポストプロセスシェーダーを差し込むための汎用パス記述子
     * @details エンジン側はシェーダーの中身やゲーム固有仕様を一切知らず、
     *          指定された PSO と定数バッファ (RootSlot::Special / b6) をバインドして 1 パス実行する。
     */
    struct CustomPostProcessPass {
        ID3D12PipelineState* pso = nullptr;       //!< 描画に使用するフルスクリーン用 PSO（"PostProcessBase" 継承推奨）
        D3D12_GPU_VIRTUAL_ADDRESS cbvAddress = 0; //!< アプリ固有パラメータ用 CBV（b6 にバインド、不要なら 0）
        Layer layer = Layer::PreUI;               //!< 挿入先レイヤー
    };

    /**
     * @brief アプリケーション固有のカスタムポストプロセスパスを今フレームの描画キューへ登録する
     * @details スレッドセーフであり、フレーム開始時（BeginFrame）にスナップショット化されて自動クリアされる。
     * @param[in] pass カスタムポストプロセスパス記述子
     */
    void SubmitCustomPass(const CustomPostProcessPass& pass);

    /**
     * @brief 指定レイヤーで今フレーム有効なカスタムポストプロセスパス一覧を取得する
     */
    const std::vector<CustomPostProcessPass>& GetActiveCustomPasses(Layer layer) const;

    /**
     * @brief 登録されたカスタムポストプロセスパスを 1 パス描画実行する
     */
    void ExecuteCustomPass(ID3D12GraphicsCommandList* commandList, const CustomPostProcessPass& pass,
                           Irufemi::RenderTexture* srcTexture, D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle);

    /// @brief Bindless定数バッファのリングオフセットを上限内で進める
    void TryIncrementBindlessOffset() {
        if (bindlessBufferOffset_ + 1 < kMaxPostProcessBufferEntries) {
            bindlessBufferOffset_++;
        }
    }
    /// @brief Combined定数バッファのリングオフセットを上限内で進める
    void TryIncrementCombinedOffset() {
        if (combinedBufferOffset_ + 1 < kMaxPostProcessBufferEntries) {
            combinedBufferOffset_++;
        }
    }

    /**
     * @brief エフェクトの実行ランナーを取得する
     */
    PostProcessRunner* GetRunner() const {
        return runner_.get();
    }

    /**
     * @brief オブジェクト固有のカスタムパラメータ用スロットを確保する
     * @param objectId オブジェクト固有の識別子
     * @return 割り当てられたスロット番号
     */
    uint32_t AllocateCustomEffectSlot(uint64_t objectId);

    /**
     * @brief オブジェクト固有のカスタムパラメータ用スロットを解放する
     * @param objectId オブジェクト固有の識別子
     */
    void FreeCustomEffectSlot(uint64_t objectId);

    /**
     * @brief カスタムパラメータの値を設定する
     * @param slot スロット番号
     * @param params 設定するパラメータ
     */
    void SetCustomEffectParams(uint32_t slot, const CustomEffectParams& params);

    /**
     * @brief カスタムパラメータの値を取得する
     * @param slot スロット番号
     * @return 設定されているパラメータ
     */
    CustomEffectParams GetCustomEffectParams(uint32_t slot) const;

    /**
     * @brief すべてのカスタムエフェクトスロットを初期化する
     */
    void ResetCustomEffectSlots();

    /**
     * @brief カスタムエフェクト定数バッファのGPU仮想アドレスを取得する
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetCustomEffectParamsGpuAddress(uint32_t slot) const;

    /**
     * @brief 重力波ディストーションを発火する
     * @param centerUV 歪み中心スクリーンUV (0.0〜1.0)
     * @param intensity 歪みの最大強度
     * @param duration 演出持続時間（秒）
     * @param maxRadius 最大波面半径
     * @param chromaticRatio 色収差比率
     * @param waveWidth 波の幅
     */
    void TriggerGravityDistortion(const Irufemi::Vector2& centerUV, float intensity = 0.10f, float duration = 0.5f,
                                  float maxRadius = 1.3f, float chromaticRatio = 0.035f, float waveWidth = 0.18f);

    // --- 各ポストプロセスパラメータへの安全な委譲アクセサ（Facade API） ---
    /// @brief フェードエフェクトパラメータの編集・取得
    FadeParams& EditFadeParams();
    const FadeParams& GetFadeParams() const;
    /// @brief 放射状ブラーパラメータの編集・取得
    RadialBlurParams& EditRadialBlurParams();
    const RadialBlurParams& GetRadialBlurParams() const;
    /// @brief 色収差パラメータの編集・取得
    ChromaticAberrationParams& EditChromaticAberrationParams();
    const ChromaticAberrationParams& GetChromaticAberrationParams() const;
    /// @brief ディスプレイスメントマップパラメータの編集・取得
    DisplacementMapParams& EditDisplacementMapParams();
    const DisplacementMapParams& GetDisplacementMapParams() const;
    /// @brief 重力波ディストーションパラメータの編集・取得
    GravityDistortionParams& EditGravityDistortionParams();
    const GravityDistortionParams& GetGravityDistortionParams() const;
    /// @brief ブラックホール／超新星パラメータの編集・取得
    BlackHoleSupernovaParams& EditBlackHoleSupernovaParams();
    const BlackHoleSupernovaParams& GetBlackHoleSupernovaParams() const;
    /// @brief バンド・デシネ調アウトラインパラメータの編集・取得
    BandeDessineeOutlineParams& EditBandeDessineeOutlineParams();
    const BandeDessineeOutlineParams& GetBandeDessineeOutlineParams() const;
    /// @brief 超高圧電磁カタクリズムパラメータの編集・取得
    LightningCataclysmParams& EditLightningCataclysmParams();
    const LightningCataclysmParams& GetLightningCataclysmParams() const;
    /// @brief ディゾルブパラメータの編集・取得
    DissolveParams& EditDissolveParams();
    const DissolveParams& GetDissolveParams() const;
    /// @brief スライドパラメータの編集・取得
    SlideParams& EditSlideParams();
    const SlideParams& GetSlideParams() const;
    /// @brief ノイズパラメータの編集・取得
    NoiseParams& EditNoiseParams();
    const NoiseParams& GetNoiseParams() const;
    /// @brief グリッチパラメータの編集・取得
    GlitchParams& EditGlitchParams();
    const GlitchParams& GetGlitchParams() const;
    /// @brief ビネットパラメータの編集・取得
    VignetteParams& EditVignetteParams();
    const VignetteParams& GetVignetteParams() const;
    /// @brief 深度ベースアウトラインパラメータの編集・取得
    OutlineParams& EditOutlineParams();
    const OutlineParams& GetOutlineParams() const;
    /// @brief HSV色調整パラメータの編集・取得
    HSVParams& EditHSVParams();
    const HSVParams& GetHSVParams() const;
    /// @brief トーンマッピングパラメータの編集・取得
    ToneMappingParams& EditToneMappingParams();
    const ToneMappingParams& GetToneMappingParams() const;
    /// @brief ブルームパラメータの編集・取得
    BloomParams& EditBloomParams();
    const BloomParams& GetBloomParams() const;
    /// @brief ライトシャフトパラメータの編集・取得
    LightShaftsParams& EditLightShaftsParams();
    const LightShaftsParams& GetLightShaftsParams() const;
    /// @brief デュアルカワセブラーパラメータの編集・取得
    DualKawaseBlurParams& EditDualKawaseBlurParams();
    const DualKawaseBlurParams& GetDualKawaseBlurParams() const;
    /// @brief 被写界深度パラメータの編集・取得
    DepthOfFieldParams& EditDepthOfFieldParams();
    const DepthOfFieldParams& GetDepthOfFieldParams() const;
    /// @brief 方向ブラーパラメータの編集・取得
    DirectionalBlurParams& EditDirectionalBlurParams();
    const DirectionalBlurParams& GetDirectionalBlurParams() const;
    /// @brief ハーフトーンパラメータの編集・取得
    HalftoneParams& EditHalftoneParams();
    const HalftoneParams& GetHalftoneParams() const;
    /// @brief 輝度ベースアウトラインパラメータの編集・取得
    LuminanceOutlineParams& EditLuminanceOutlineParams();
    const LuminanceOutlineParams& GetLuminanceOutlineParams() const;
    /// @brief ピクセレーションパラメータの編集・取得
    PixelationParams& EditPixelationParams();
    const PixelationParams& GetPixelationParams() const;
    /// @brief 点描画パラメータの編集・取得
    PointillismParams& EditPointillismParams();
    const PointillismParams& GetPointillismParams() const;
    /// @brief ポスタリゼーションパラメータの編集・取得
    PosterizationParams& EditPosterizationParams();
    const PosterizationParams& GetPosterizationParams() const;

    /// @brief ディゾルブ用ノイズテクスチャのSRVインデックスを設定・取得する
    void SetDissolveNoiseIndex(int32_t index, uint32_t srvIndex) {
        if (index >= 0 && index < 2) {
            dissolveNoiseIndex_[index] = srvIndex;
        }
    }
    uint32_t GetDissolveNoiseIndex(int32_t index) const {
        if (index >= 0 && index < 2) {
            return dissolveNoiseIndex_[index];
        }
        return 0;
    }

    /// @brief 深度バッファのSRVインデックスを設定・取得する
    void SetDepthSrvIndex(uint32_t srvIndex) {
        depthSrvIndex_ = srvIndex;
    }
    uint32_t GetDepthSrvIndex() const {
        return depthSrvIndex_;
    }

    /// @brief 法線バッファのSRVインデックスを設定・取得する
    void SetNormalSrvIndex(uint32_t srvIndex) {
        normalSrvIndex_ = srvIndex;
    }
    uint32_t GetNormalSrvIndex() const {
        return normalSrvIndex_;
    }

    /// @brief マテリアルバッファのSRVインデックスを設定・取得する
    void SetMaterialSrvIndex(uint32_t srvIndex) {
        materialSrvIndex_ = srvIndex;
    }
    uint32_t GetMaterialSrvIndex() const {
        return materialSrvIndex_;
    }

    /// @brief 速度バッファのSRVインデックスを設定・取得する
    void SetVelocitySrvIndex(uint32_t srvIndex) {
        velocitySrvIndex_ = srvIndex;
    }
    uint32_t GetVelocitySrvIndex() const {
        return velocitySrvIndex_;
    }

    // --- サブエフェクト（IPostProcessEffect）向け描画連携API ---
    /// @brief ポストプロセス用ルートシグネチャを取得する
    ID3D12RootSignature* GetRootSignature() const {
        return rootSig_;
    }
    /// @brief 統合ポストプロセス用PSOを取得する
    /// @param[in] isFinal 最終バックバッファ出力用PSOか
    /// @return 対応するPSO
    ID3D12PipelineState* GetCombinedPSO(bool isFinal) const {
        return isFinal ? finalCombinedPSO_.Get() : combinedPSO_.Get();
    }
    /// @brief 平滑化ブラー用PSOを取得する
    /// @param[in] isFinal 最終バックバッファ出力用PSOか
    /// @return 対応するPSO
    ID3D12PipelineState* GetSmoothingBlurPSO(bool isFinal) const {
        return isFinal ? finalSmoothingBlurPSO_.Get() : smoothingBlurPSO_.Get();
    }
    /// @brief ガウスブラー用PSOを取得する
    /// @param[in] isFinal 最終バックバッファ出力用PSOか
    /// @return 対応するPSO
    ID3D12PipelineState* GetGaussianBlurPSO(bool isFinal) const {
        return isFinal ? finalGaussianBlurPSO_.Get() : gaussianBlurPSO_.Get();
    }
    /**
     * @brief 分離可能平滑化ブラーの方向パラメータを指定スロットへ書き込み、GPU仮想アドレスを返す
     * @param direction ぼかし方向（水平: {1,0}, 垂直: {0,1}）
     * @param slotIndex 書き込み先スロット（0: 水平パス, 1: 垂直パス）
     * @return バインド可能な定数バッファGPU仮想アドレス
     */
    D3D12_GPU_VIRTUAL_ADDRESS UploadSmoothingDirection(const Irufemi::Vector2& direction, uint32_t slotIndex = 0) {
        smoothingParams_.direction = direction;
        if (!mappedSmoothing_ || !smoothingCB_) {
            return 0;
        }
        const uint32_t clampedSlot = (slotIndex < kSeparableBlurCBSlots) ? slotIndex : 0;
        const size_t offset = static_cast<size_t>(clampedSlot) * kSeparableBlurCBStride;
        *reinterpret_cast<SmoothingParams*>(mappedSmoothing_ + offset) = smoothingParams_;
        return smoothingCB_->GetGPUVirtualAddress() + offset;
    }
    /**
     * @brief 分離可能ガウスブラーの方向パラメータを指定スロットへ書き込み、GPU仮想アドレスを返す
     * @param direction ぼかし方向（水平: {1,0}, 垂直: {0,1}）
     * @param slotIndex 書き込み先スロット（0: 水平パス, 1: 垂直パス）
     * @return バインド可能な定数バッファGPU仮想アドレス
     */
    D3D12_GPU_VIRTUAL_ADDRESS UploadGaussianDirection(const Irufemi::Vector2& direction, uint32_t slotIndex = 0) {
        gaussianParams_.direction = direction;
        if (!mappedGaussian_ || !gaussianCB_) {
            return 0;
        }
        const uint32_t clampedSlot = (slotIndex < kSeparableBlurCBSlots) ? slotIndex : 0;
        const size_t offset = static_cast<size_t>(clampedSlot) * kSeparableBlurCBStride;
        *reinterpret_cast<GaussianParams*>(mappedGaussian_ + offset) = gaussianParams_;
        return gaussianCB_->GetGPUVirtualAddress() + offset;
    }
    /// @brief 平滑化ブラーの方向パラメータをスロット0へ更新する
    void UpdateSmoothingDirection(const Irufemi::Vector2& direction) {
        UploadSmoothingDirection(direction, 0);
    }
    /// @brief ガウスブラーの方向パラメータをスロット0へ更新する
    void UpdateGaussianDirection(const Irufemi::Vector2& direction) {
        UploadGaussianDirection(direction, 0);
    }
    /// @brief 統合ポストプロセス用定数バッファ構造体の編集参照を取得する
    CombinedParams& EditCombinedParams() {
        return combinedParams_;
    }
    /// @brief Bindlessパラメータをリングバッファへ書き込み、GPU仮想アドレスを返す
    /// @param[in] params 書き込むBindlessパラメータ
    /// @return バインド用GPU仮想アドレス
    D3D12_GPU_VIRTUAL_ADDRESS UploadBindlessCB(const BindlessParams& params) {
        if (!mappedBindless_ || !bindlessCB_) {
            return 0;
        }
        const uint32_t offset = bindlessBufferOffset_;
        mappedBindless_[offset] = params;
        const D3D12_GPU_VIRTUAL_ADDRESS addr =
            bindlessCB_->GetGPUVirtualAddress() + static_cast<size_t>(offset) * sizeof(BindlessParams);
        TryIncrementBindlessOffset();
        return addr;
    }
    /// @brief 現在の統合ポストプロセスパラメータをリングバッファへ書き込み、GPU仮想アドレスを返す
    /// @return バインド用GPU仮想アドレス
    D3D12_GPU_VIRTUAL_ADDRESS UploadCombinedCB() {
        if (!mappedCombined_ || !combinedCB_) {
            return 0;
        }
        const uint32_t offset = combinedBufferOffset_;
        mappedCombined_[offset] = combinedParams_;
        const D3D12_GPU_VIRTUAL_ADDRESS addr =
            combinedCB_->GetGPUVirtualAddress() + static_cast<size_t>(offset) * sizeof(CombinedParams);
        TryIncrementCombinedOffset();
        return addr;
    }
    /// @brief カスタムエフェクトパラメータ配列定数バッファのGPU仮想アドレスを取得する
    /// @return GPU仮想アドレス（未初期化時は0）
    D3D12_GPU_VIRTUAL_ADDRESS GetCustomEffectParamsCBAddress() const {
        return customEffectParamsCB_ ? customEffectParamsCB_->GetGPUVirtualAddress() : 0;
    }

    /**
     * @brief 各ポストプロセスエフェクト用パイプラインステート（PSO）を生成する
     */
    void CreatePSOs();

    /**
     * @brief 各ポストプロセスエフェクト用定数バッファ（CBV）を生成する
     */
    void CreateConstantBuffers();

    /**
     * @brief 単一のポストプロセスマルチパス描画を実行する
     */
    void DrawSinglePass(ID3D12GraphicsCommandList* commandList, Mode mode, Irufemi::RenderTexture* srcTexture,
                        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle, bool isFinalPass = false,
                        ID3D12PipelineState* psoOverride = nullptr, D3D12_GPU_VIRTUAL_ADDRESS cbvOverride = 0);

    /**
     * @brief アップロードヒープ上に定数バッファ用リソースを作成する
     */
    Microsoft::WRL::ComPtr<ID3D12Resource> CreateBuffer(size_t size);

private:
    IrufemiEngine* engine_ = nullptr;
    Irufemi::DirectXCommon* dxCommon_ = nullptr;
    ID3D12Device* device_ = nullptr;
    ID3D12RootSignature* rootSig_ = nullptr;
    DXGI_FORMAT rtvFormat_ = DXGI_FORMAT_UNKNOWN;

    mutable std::mutex modesMutex_;
    std::vector<Mode> activePreUI_;
    std::vector<PostProcessModeInfo> pendingPreUI_;

    std::vector<Mode> activePostUI_;
    std::vector<PostProcessModeInfo> pendingPostUI_;

    mutable std::mutex customParamsMutex_;
    std::array<CustomEffectParams, kMaxCustomEffectParams> persistentCustomParams_{};
    std::array<bool, kMaxCustomEffectParams> slotOccupied_{};
    std::unordered_map<uint64_t, uint32_t> objectToSlotMap_;
    std::vector<uint32_t> freeSlots_;
    Microsoft::WRL::ComPtr<ID3D12Resource> customEffectParamsCB_;
    CustomEffectParams* mappedCustomEffectParams_ = nullptr;

    // アプリケーション拡張用カスタムポストプロセスパス（フレーム単位スナップショット）
    std::mutex customPassesMutex_;
    std::vector<CustomPostProcessPass> pendingCustomPassesPreUI_;
    std::vector<CustomPostProcessPass> pendingCustomPassesPostUI_;
    std::vector<CustomPostProcessPass> activeCustomPassesPreUI_;
    std::vector<CustomPostProcessPass> activeCustomPassesPostUI_;

    // 単一パス用フォールバック PSO
    std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, 40> psos_;
    std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, 40> finalPsos_;

    // 統合ポストプロセス (Uber-Shader) 用 PSO
    Microsoft::WRL::ComPtr<ID3D12PipelineState> combinedPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> finalCombinedPSO_;

    // 分離可能フィルタ用 PSO
    Microsoft::WRL::ComPtr<ID3D12PipelineState> smoothingBlurPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> finalSmoothingBlurPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> gaussianBlurPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> finalGaussianBlurPSO_;

    static constexpr size_t kSeparableBlurCBStride = 256;
    static constexpr uint32_t kSeparableBlurCBSlots = 2;

    Microsoft::WRL::ComPtr<ID3D12Resource> smoothingCB_;
    uint8_t* mappedSmoothing_ = nullptr;
    SmoothingParams smoothingParams_;

    Microsoft::WRL::ComPtr<ID3D12Resource> gaussianCB_;
    uint8_t* mappedGaussian_ = nullptr;
    GaussianParams gaussianParams_;

    // アウトライン一括ミュートフラグ（シネマティック演出等で使用）
    bool isOutlineMuted_ = false;

    // 重力波ディストーション演出用状態
    GravityDistortionParams gravityDistortionParams_{};
    bool gravityDistortionActive_ = false;
    float gravityDistortionTimer_ = 0.0f;
    float gravityDistortionDuration_ = 0.5f;
    float gravityDistortionBaseIntensity_ = 0.08f;
    float gravityDistortionMaxRadius_ = 1.2f;

    // 統合定数バッファ
    Microsoft::WRL::ComPtr<ID3D12Resource> combinedCB_;
    CombinedParams* mappedCombined_ = nullptr;
    CombinedParams combinedParams_{};
    uint32_t combinedBufferOffset_ = 0;

    Microsoft::WRL::ComPtr<ID3D12Resource> bindlessCB_;
    BindlessParams* mappedBindless_ = nullptr;
    uint32_t bindlessBufferOffset_ = 0;

    uint32_t depthSrvIndex_ = 0;
    uint32_t normalSrvIndex_ = 0;
    uint32_t materialSrvIndex_ = 0;
    uint32_t velocitySrvIndex_ = 0;
    uint32_t dissolveNoiseIndex_[2]{0};

    std::unique_ptr<PostProcessRunner> runner_;
};

} // namespace Irufemi
