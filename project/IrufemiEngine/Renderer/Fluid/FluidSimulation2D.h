#pragma once

#include "Renderer/Compute/IComputeTask.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector4.h"
#include <d3d12.h>
#include <wrl/client.h>
#include <array>
#include <memory>
#include <mutex>
#include <vector>

namespace Irufemi {
class DirectXCommon;

/**
 * @class FluidSimulation2D
 * @brief 2D GPGPU 非圧縮性 Navier-Stokes 流体シミュレーター (Eulerian Grid)
 * @details Jos Stam の Stable Fluids アルゴリズムを DirectX 12 Compute Shader 上で完全実装。
 *          半ラグランジュ移流、外力・染料注入、渦度閉じ込め（Vorticity Confinement）、
 *          および Jacobi 反復による圧力ポアソン方程式の求解を毎フレーム実行し、
 *          高品位な流速場（Velocity Field）と濃度場（Density/Color Field）を提供します。
 */
class FluidSimulation2D : public Irufemi::IComputeTask {
public: // 内部定数・構造体
    /**
     * @struct InjectionRequest
     * @brief フレームごとの外力・染料注入リクエスト
     */
    struct InjectionRequest {
        Irufemi::Vector2 posUV{0.5f, 0.5f};             //!< 注入中心UV (0.0 - 1.0)
        Irufemi::Vector2 velocity{0.0f, 0.0f};          //!< 注入速度ベクトル (UV/sec)
        Irufemi::Vector4 color{1.0f, 1.0f, 1.0f, 1.0f}; //!< 注入カラー・濃度 (RGBA)
        float radius = 0.05f;                           //!< 影響半径 (UV空間)
        float vortexStrength = 0.0f;                    //!< 重力特異点（回転渦）強度
        float pullStrength = 0.0f;                      //!< 重力特異点（吸引力）強度
        float type = 0.0f;                              //!< 0: 通常速度, 1: 染料, 2: 重力特異点
    };

    /**
     * @struct SimulationParams
     * @brief 定数バッファ (HLSL b0 整合用)
     */
    static constexpr float kMinDeltaTime = 0.0001f;              ///< 数値発散・ゼロ除算防止用の最小タイムステップ閾値
    static constexpr float kDefaultFluidTimestep = 1.0f / 60.0f; ///< 初期値および極小dt時の安定化フォールバックステップ

    /**
     * @struct SimulationParams
     * @brief 2D流体シミュレーションコンピュートシェーダー用定数バッファ構造体（HLSL b0 対応）
     */
    struct alignas(256) SimulationParams {
        Irufemi::Vector2 resolution{256.0f, 256.0f};
        Irufemi::Vector2 invResolution{1.0f / 256.0f, 1.0f / 256.0f};
        float deltaTime = kDefaultFluidTimestep;
        float dissipationVel = 0.995f;
        float dissipationDen = 0.990f;
        float vorticityScale = 2.5f;
        float pad[2]{};
    };
    static_assert(sizeof(SimulationParams) % 256 == 0, "SimulationParams size must be a multiple of 256 bytes.");

    /**
     * @struct InjectionParamsCB
     * @brief 外力注入定数バッファ (HLSL b1 整合用)
     */
    struct alignas(256) InjectionParamsCB {
        Irufemi::Vector2 injectPosUV{0.5f, 0.5f};
        Irufemi::Vector2 injectVelocity{0.0f, 0.0f};
        Irufemi::Vector4 injectColor{1.0f, 1.0f, 1.0f, 1.0f};
        float injectRadius = 0.05f;
        float vortexStrength = 0.0f;
        float pullStrength = 0.0f;
        float injectType = 0.0f;
    };
    static_assert(sizeof(InjectionParamsCB) % 256 == 0, "InjectionParamsCB size must be a multiple of 256 bytes.");

    static constexpr uint32_t kMaxInjectionsPerFrame = 64; ///< 1フレームあたりの最大外力・染料注入スロット数

public: // メンバ関数
    /// @brief コンストラクタ・デストラクタ
    FluidSimulation2D() = default;
    ~FluidSimulation2D() override;

    FluidSimulation2D(const FluidSimulation2D&) = delete;
    FluidSimulation2D& operator=(const FluidSimulation2D&) = delete;

    /**
     * @brief 流体シミュレーターの初期化
     * @param[in] dxCommon DirectX 共通基盤へのポインタ
     * @param[in] width グリッド横解像度 (推奨: 256)
     * @param[in] height グリッド縦解像度 (推奨: 256)
     */
    void Initialize(Irufemi::DirectXCommon* dxCommon, uint32_t width = 256, uint32_t height = 256);

    /**
     * @brief 毎フレームの更新（パラメータ更新・外力キュー管理）
     * @param[in] deltaTime フレーム間経過時間 (秒)
     */
    void Update(float deltaTime);

    /**
     * @brief Compute Shader の一括ディスパッチ（IComputeTask 実装）
     * @details DrawManagerのExecuteComputePasses()により毎フレーム描画前に呼び出されます。
     */
    void DispatchCompute() override;

    /**
     * @brief 描画前（RenderGraph構築時）にリソースの依存状態を宣言する (IComputeTask 実装)
     * @details RenderGraphの自動バリア制御により、ComputePass前にUAVステートへの遷移を保証します。
     */
    void Setup(Irufemi::RenderGraphBuilder& builder) override;

    /**
     * @brief 流体場に局所的な速度ベクトル（力）を注入する
     * @param[in] uv 注入位置 (0.0 - 1.0)
     * @param[in] velocity 速度ベクトル (UV/sec)
     * @param[in] radius 影響半径 (UV空間)
     */
    void AddForce(const Irufemi::Vector2& uv, const Irufemi::Vector2& velocity, float radius);

    /**
     * @brief 流体場に局所的な染料・星雲エネルギー（濃度）を注入する
     * @param[in] uv 注入位置 (0.0 - 1.0)
     * @param[in] color 注入するカラー・濃度 (RGBA)
     * @param[in] radius 影響半径 (UV空間)
     */
    void AddDensity(const Irufemi::Vector2& uv, const Irufemi::Vector4& color, float radius);

    /**
     * @brief 重力特異点（引力＋回転スワール）を局所注入する
     * @param[in] uv 特異点中心 (0.0 - 1.0)
     * @param[in] pullStrength 吸引力強度
     * @param[in] swirlStrength 渦巻き回転強度
     * @param[in] radius 影響半径
     */
    void AddGravityVortex(const Irufemi::Vector2& uv, float pullStrength, float swirlStrength, float radius);

    /**
     * @brief 流体場（速度・濃度・未処理外力）を完全にゼロリセットする
     */
    void Reset();

    /**
     * @brief 描画シェーダー用 濃度テクスチャ SRV を取得
     */
    D3D12_GPU_DESCRIPTOR_HANDLE GetDensitySRV() const;

    /**
     * @brief 描画シェーダー用 速度テクスチャ SRV を取得
     */
    D3D12_GPU_DESCRIPTOR_HANDLE GetVelocitySRV() const;

    /**
     * @brief 速度テクスチャリソースを取得（RenderGraph自動バリア用、index = -1 の場合は現在の読み取り面）
     */
    ID3D12Resource* GetVelocityResource(int32_t index = -1) const;

    /**
     * @brief 濃度テクスチャリソースを取得（RenderGraph自動バリア用、index = -1 の場合は現在の読み取り面）
     */
    ID3D12Resource* GetDensityResource(int32_t index = -1) const;

    /**
     * @brief 速度減衰率を設定する [0.90 - 1.00]
     */
    void SetVelocityDissipation(float factor) {
        dissipationVel_ = factor;
    }

    /**
     * @brief 濃度減衰率を設定する [0.90 - 1.00]
     */
    void SetDensityDissipation(float factor) {
        dissipationDen_ = factor;
    }

    /**
     * @brief 渦度閉じ込め強度を設定する [0.0 - 5.0]
     */
    void SetVorticityScale(float scale) {
        vorticityScale_ = scale;
    }

    /**
     * @brief Jacobi 圧力反復回数を設定する (推奨: 15 - 25)
     */
    void SetJacobiIterations(uint32_t iterations) {
        jacobiIterations_ = iterations;
    }

private: // 内部ヘルパー
    /// @brief 流体シミュレーション用の各テクスチャリソースを作成する
    void CreateTextures();
    /// @brief SRV/UAVデスクリプタを作成する
    void CreateDescriptors();
    /// @brief コンピュートシェーダー用パイプラインステートを作成する
    void CreatePipelines();

private: // メンバ変数
    Irufemi::DirectXCommon* dxCommon_ = nullptr;
    uint32_t width_ = 256;
    uint32_t height_ = 256;
    float deltaTime_ = kDefaultFluidTimestep;
    float dissipationVel_ = 0.995f;
    float dissipationDen_ = 0.990f;
    float vorticityScale_ = 2.5f;
    uint32_t jacobiIterations_ = 20;

    // ピンポンインデックス
    uint32_t velocityPingPong_ = 0;
    uint32_t densityPingPong_ = 0;
    uint32_t pressurePingPong_ = 0;

    // テクスチャリソース
    Microsoft::WRL::ComPtr<ID3D12Resource> velocityTex_[2];
    Microsoft::WRL::ComPtr<ID3D12Resource> densityTex_[2];
    Microsoft::WRL::ComPtr<ID3D12Resource> pressureTex_[2];
    Microsoft::WRL::ComPtr<ID3D12Resource> divergenceTex_;

    // 定数バッファ（Frames-in-Flight マルチバッファリング対応）
    Irufemi::ConstantBuffer<SimulationParams> globalParamsCB_;
    SimulationParams globalParams_{};
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, Irufemi::kMaxFramesInFlight> injectParamsCB_;
    std::array<InjectionParamsCB*, Irufemi::kMaxFramesInFlight> mappedInjectParams_{};

    // エンジンの統一 DescriptorPool (SRV / UAV) インデックス
    uint32_t velocitySrvIndices_[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t densitySrvIndices_[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t pressureSrvIndices_[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t divergenceSrvIndex_ = 0xFFFFFFFFu;

    uint32_t velocityUavIndices_[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t densityUavIndices_[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t pressureUavIndices_[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t divergenceUavIndex_ = 0xFFFFFFFFu;

    // パイプライン (エンジンの dxCommon_->GetComputeRootSignature() を共有)
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoAdvect_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoInject_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoVorticity_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoDivergence_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoJacobi_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoProject_;

    // フレームごとの外力注入キュー（マルチスレッド保護）
    mutable std::mutex queueMutex_;
    std::vector<InjectionRequest> injectionQueue_;
    bool needsReset_ = true; //!< 起動直後にGPU上の未初期化VRAMゴミデータを確実にゼロクリアするフラグ
};

} // namespace Irufemi
