#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include <cstdint>

#include "Core/System/IrufemiEngine.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/RootSignatureConfig.h"
#include "RHI/DirectX12/ShadowMap.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "Renderer/DrawManager.h"
#include "Renderer/Fluid/FluidSimulation2D.h"
#include "Platform/Input/InputManager.h"
#include <algorithm>
#include "Core/Math/MathFunction.h"
#include "Core/Utility/ErrorUtility.h"

using namespace Irufemi;

namespace {
constexpr int32_t kInitialSnapFrames = 5;
constexpr float kDensityDissipation = 0.92f;
constexpr float kVelocityDissipation = 0.925f;

const Irufemi::Vector2 kVortexCenterUV{0.5f, 0.42f};
constexpr float kBaseSwirlStrength = 0.65f;

constexpr float kPulseTimerSpeed = 0.9f;
constexpr float kPulseInitialTimer = 0.001f;

constexpr float kMouseFollowSpeed = 14.0f;
constexpr float kWarpThresholdDist = 0.10f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxRawSpeed = 3.5f;
constexpr float kVelocityFollowSpeed = 10.0f;

constexpr float kMinForceTriggerSpeed = 0.010f;
constexpr float kMouseForceScale = 6.0f;
constexpr float kMouseForceRadius = 0.028f;

constexpr float kPulseVortexPullStrength = 22.0f;
constexpr float kPulseVortexSwirlStrength = 26.0f;
constexpr float kPulseVortexRadius = 0.42f;

constexpr float kTrailFadeRate = 1.6f;
constexpr float kTrailSpawnMinDist = 0.012f;
constexpr float kTrailSpawnMinSpeed = 0.05f;
constexpr float kTrailInitialLifeScale = 0.9f;
constexpr float kTrailInitialLifeMin = 0.4f;
constexpr float kTrailIdleSpeedThreshold = 0.02f;
constexpr float kTrailIdleFadeRate = 3.0f;

constexpr float kImpactPulsePowerMultiplier = 1.5f;
constexpr float kImpactVortexPullStrength = 55.0f;
constexpr float kImpactVortexSwirlStrength = 75.0f;
constexpr float kImpactVortexRadius = 0.55f;
constexpr int32_t kNumRadialDirections = 8;
constexpr float kRadialForceBaseMagnitude = 18.0f;
constexpr float kRadialForceRadius = 0.16f;
constexpr float kTwoPi = 6.2831853f;
constexpr float kRadialSpawnOffset = 0.045f;
const Irufemi::Vector4 kImpactDyeColor{0.20f, 0.95f, 1.0f, 1.0f};
constexpr float kImpactDyeMaxPower = 1.8f;
constexpr float kImpactDyeRadius = 0.28f;

constexpr uint32_t kFullscreenTriangleVertexCount = 3;
} // namespace

TitleCosmicNebulaComponent::~TitleCosmicNebulaComponent() = default;

void TitleCosmicNebulaComponent::Initialize() {
    CreateConstantBuffer();
    initialSnapFrames_ = kInitialSnapFrames;

    // タイトル星雲用に流体減衰率を最適化＆前シーンの残存運動量を完全ゼロリセット
    if (auto engine = GetEngine()) {
        if (auto fluid = engine->GetFluidSimulation()) {
            fluid->Reset();
            fluid->SetDensityDissipation(kDensityDissipation);   // 濃度減衰率
            fluid->SetVelocityDissipation(kVelocityDissipation); // 速度減衰率（約0.5秒でスッと自然に消える減衰）
        }
    }
}

void TitleCosmicNebulaComponent::OnRegisterProperties() {
    // インスペクタ用
}

void TitleCosmicNebulaComponent::CreateConstantBuffer() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto dx = engine->GetDirectXCommon();
    if (!dx) {
        return;
    }

    // 初期状態の正常パラメータを設定（未初期化 {0,0} 描画による画面左上への歪み・破綻を根絶）
    params_.centerUV = {kVortexCenterUV.x, kVortexCenterUV.y, 0.0f, 0.0f};
    params_.mouseUV = {0.5f, 0.5f, 0.0f, 0.0f};
    params_.swirlStrength = kBaseSwirlStrength * swirlMultiplier_;
    params_.density = 1.0f;
    params_.time = 0.0f;
    params_.pulseIntensity = 0.0f;
    for (auto& p : params_.trailPoints) {
        p = {0.5f, 0.5f, 0.0f, 0.0f};
    }

    constantBuffer_.Initialize(dx);
    constantBuffer_.UpdateAll(params_);
}

void TitleCosmicNebulaComponent::Update() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float deltaTime = engine->GetDeltaTime();
    if (deltaTime <= 0.0f) {
        return;
    }

    totalTime_ += deltaTime;

    // 出撃パルスタイマー進行（約1.1秒間持続し、自機加速と同期して美しく広がる）
    if (isPulseActive_) {
        pulseTimer_ += deltaTime * kPulseTimerSpeed;
        if (pulseTimer_ >= 1.0f) {
            pulseTimer_ = 0.0f;
            isPulseActive_ = false;
        }
    }

    // マウスカーソル追従 & 移動アクティビティ計算（ゲーム画面論理解像度 1280 x 720 基準）
    Irufemi::Vector2 targetMousePos = smoothedMousePos_;
    bool isLeftClicked = false;
    if (auto inputManager = engine->GetInputManager()) {
        // マウス、ゲームパッド、およびデモ自動巡回に対応する統合仮想カーソル座標を取得
        targetMousePos = inputManager->GetVirtualCursorPosition();

        if (inputManager->IsCursorActionPressed()) {
            isLeftClicked = true;
        }
        if (auto mouse = inputManager->GetMouse()) {
            if (mouse->IsButtonPressed(Mouse::Button::Left)) {
                isLeftClicked = true;
            }
        }
    }

    // ゲーム画面の解像度（SceneViewPanel の仮想マウス座標系と一致）
    Irufemi::Vector2 gameRes = engine->GetGameResolution();
    float gameWidth = gameRes.x;
    float gameHeight = gameRes.y;

    // 起動直後・シーン開始直後の初期スナップ（最初の5フレーム間は外力注入を完全遮断し、デモやOSカーソルの初期位置へ同期）
    if (initialSnapFrames_ > 0) {
        --initialSnapFrames_;
        smoothedMousePos_ = targetMousePos;
        smoothedMouseUV_.x = std::clamp(smoothedMousePos_.x / gameWidth, 0.0f, 1.0f);
        smoothedMouseUV_.y = std::clamp(smoothedMousePos_.y / gameHeight, 0.0f, 1.0f);
        prevRawMouseUV_ = smoothedMouseUV_;
        smoothedVelocity_ = {0.0f, 0.0f};

        // 初期スナップフレームでも正常パラメータを確定（GPU反映は描画パス内で現フレームスロットへ安全書込）
        params_.centerUV = {kVortexCenterUV.x, kVortexCenterUV.y, collapseProgress_, 0.0f};
        params_.mouseUV = {smoothedMouseUV_.x, smoothedMouseUV_.y, 0.0f, 0.0f};
        params_.swirlStrength = kBaseSwirlStrength * swirlMultiplier_;
        params_.density = 1.0f;
        params_.time = totalTime_;
        return; // 初期スナップフレームは物理外力の注入を行わずにリターン
    }

    // 滑らかな追従補間 (Smooth Damp)
    float lerpFactor = std::clamp(deltaTime * kMouseFollowSpeed, 0.0f, 1.0f);
    smoothedMousePos_.x += (targetMousePos.x - smoothedMousePos_.x) * lerpFactor;
    smoothedMousePos_.y += (targetMousePos.y - smoothedMousePos_.y) * lerpFactor;

    // ゲーム画面に対する正確な正規化 UV (0.0 - 1.0)
    smoothedMouseUV_.x = std::clamp(smoothedMousePos_.x / gameWidth, 0.0f, 1.0f);
    smoothedMouseUV_.y = std::clamp(smoothedMousePos_.y / gameHeight, 0.0f, 1.0f);

    // --- 速度ベクトルの算出と瞬間ワープ安全ガード（Velocity-Aligned Wake Field） ---
    // 瞬間ワープ検知フェイルセーフ（1フレームで画面の10%以上移動した急激なジャンプ時は外力積をゼロ化）
    float frameDist = std::hypot(smoothedMouseUV_.x - prevRawMouseUV_.x, smoothedMouseUV_.y - prevRawMouseUV_.y);
    Irufemi::Vector2 rawVelocity{0.0f, 0.0f};
    if (frameDist <= kWarpThresholdDist) {
        float safeDeltaTime = (std::max)(deltaTime, kMinDeltaTime);
        rawVelocity.x = (smoothedMouseUV_.x - prevRawMouseUV_.x) / safeDeltaTime;
        rawVelocity.y = (smoothedMouseUV_.y - prevRawMouseUV_.y) / safeDeltaTime;
    } else {
        // ワープ時は平滑化速度もゼロにリセット（巨大な衝撃波の注入を物理的に根絶）
        smoothedVelocity_ = {0.0f, 0.0f};
    }
    prevRawMouseUV_ = smoothedMouseUV_;

    // 速度ベクトルの異常急加速・画面外ワープを安全にクランプ
    float rawSpeed = std::hypot(rawVelocity.x, rawVelocity.y);
    if (rawSpeed > kMaxRawSpeed) {
        rawVelocity.x = (rawVelocity.x / rawSpeed) * kMaxRawSpeed;
        rawVelocity.y = (rawVelocity.y / rawSpeed) * kMaxRawSpeed;
    }

    // 速度ベクトルの平滑化追従（過度な急激変化を緩和し、滑らかな流体の引き波を実現）
    float velLerp = std::clamp(deltaTime * kVelocityFollowSpeed, 0.0f, 1.0f);
    smoothedVelocity_.x += (rawVelocity.x - smoothedVelocity_.x) * velLerp;
    smoothedVelocity_.y += (rawVelocity.y - smoothedVelocity_.y) * velLerp;

    // --- GPGPU 流体シミュレーションへの物理注入 ---
    if (auto fluid = engine->GetFluidSimulation()) {
        // 水面的な弾性復元（手で切った乱れが約0.4〜0.5秒でスッと元に戻る減衰率）
        fluid->SetVelocityDissipation(kVelocityDissipation);

        float speed = std::hypot(smoothedVelocity_.x, smoothedVelocity_.y);
        if (speed > kMinForceTriggerSpeed) {
            // 指先・手先サイズに絞った外力ベクトル（速度場）の注入
            fluid->AddForce(smoothedMouseUV_, smoothedVelocity_ * kMouseForceScale, kMouseForceRadius);
        }

        // 出撃シーケンス突入時の重力特異点渦の注入（※通常クリックでは発火しない）
        // ベルカーブ (sin) で滑らかに立ち上がり、パルス終了時に自然にゼロへ収束
        if (isPulseActive_) {
            float pulseWave = std::sin(std::clamp(pulseTimer_, 0.0f, 1.0f) * Irufemi::Math::PI);
            fluid->AddGravityVortex(kVortexCenterUV, kPulseVortexPullStrength * pulseWave * pulsePower_,
                                    kPulseVortexSwirlStrength * pulseWave * pulsePower_, kPulseVortexRadius);
        }
    }

    // --- 曲線トレイル履歴の更新（手で水面を切ったような曲線の引き波） ---
    // 既存ノードの生存時間を減衰（約0.6秒で滑らかにフェードアウト）
    for (auto& node : trailHistory_) {
        node.life = (std::max)(0.0f, node.life - deltaTime * kTrailFadeRate);
    }

    // 移動距離と速度の判定（マウスが動いたら新しい軌跡ノードを登録）
    float distFromLast = std::hypot(smoothedMouseUV_.x - lastSpawnUV_.x, smoothedMouseUV_.y - lastSpawnUV_.y);
    float currentSpeed = std::hypot(smoothedVelocity_.x, smoothedVelocity_.y);

    if (distFromLast > kTrailSpawnMinDist && currentSpeed > kTrailSpawnMinSpeed) {
        // 後ろへシフトして新規点を先頭に挿入
        for (size_t i = kMaxTrailPoints - 1; i > 0; --i) {
            trailHistory_[i] = trailHistory_[i - 1];
        }
        trailHistory_[0].uv = smoothedMouseUV_;
        trailHistory_[0].life = std::clamp(currentSpeed * kTrailInitialLifeScale, kTrailInitialLifeMin, 1.0f);
        lastSpawnUV_ = smoothedMouseUV_;
    } else {
        // 微小移動・静止時は先頭ノードの座標を現在位置に同期
        trailHistory_[0].uv = smoothedMouseUV_;
        if (currentSpeed < kTrailIdleSpeedThreshold) {
            trailHistory_[0].life = (std::max)(0.0f, trailHistory_[0].life - deltaTime * kTrailIdleFadeRate);
        }
    }

    // 定数バッファのトレイル配列に反映
    for (size_t i = 0; i < kMaxTrailPoints; ++i) {
        params_.trailPoints[i] = {trailHistory_[i].uv.x, trailHistory_[i].uv.y, trailHistory_[i].life, 0.0f};
    }

    // パラメータ更新
    params_.pulseIntensity = isPulseActive_ ? (pulseTimer_ * pulsePower_) : 0.0f;
    params_.time = totalTime_;
    params_.swirlStrength = kBaseSwirlStrength * swirlMultiplier_;
    params_.density = 1.0f;
    // centerUV: xy = 特異点中心, z = インプロージョン崩壊進行度 [0.0 - 1.0], w = 予備
    params_.centerUV = {kVortexCenterUV.x, kVortexCenterUV.y, collapseProgress_, 0.0f};
    // mouseUV: xy = カーソル正規化UV, zw = 平滑化移動速度ベクトル (Velocity)
    params_.mouseUV = {smoothedMouseUV_.x, smoothedMouseUV_.y, smoothedVelocity_.x, smoothedVelocity_.y};
}

void TitleCosmicNebulaComponent::TriggerPulse(float power) {
    pulsePower_ = power;
    isPulseActive_ = true;
    pulseTimer_ = kPulseInitialTimer;
}

void TitleCosmicNebulaComponent::TriggerWallImpactShockwave(const Irufemi::Vector2& centerUV, float power) {
    TriggerPulse(power * kImpactPulsePowerMultiplier);

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    if (auto fluid = engine->GetFluidSimulation()) {
        // 1. 超強度重力渦巻き ＆ 吸引力（中心特異点への急激なスワール運動量注入）
        fluid->AddGravityVortex(centerUV, kImpactVortexPullStrength * power, kImpactVortexSwirlStrength * power,
                                kImpactVortexRadius);

        // 2. 円周8方向への放射状外力インパルス（星雲全体を揺るがす同心円の大波紋・津波の励起）
        const float radialForceMagnitude = kRadialForceBaseMagnitude * power;

        for (int32_t i = 0; i < kNumRadialDirections; ++i) {
            float angle = static_cast<float>(i) * (kTwoPi / static_cast<float>(kNumRadialDirections));
            Irufemi::Vector2 dir{std::cos(angle), std::sin(angle)};
            Irufemi::Vector2 injectPos = centerUV + dir * kRadialSpawnOffset;
            fluid->AddForce(injectPos, dir * radialForceMagnitude, kRadialForceRadius);
        }

        // 3. 高輝度エレクトリックシアン染料の瞬間注入（激突点から広がる眩い重力光彩）
        fluid->AddDensity(centerUV, kImpactDyeColor * (std::min)(power, kImpactDyeMaxPower), kImpactDyeRadius);
    }
}

void TitleCosmicNebulaComponent::Draw() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto drawManager = engine->GetDrawManager();
    if (!drawManager || !constantBuffer_.IsInitialized()) {
        return;
    }

    // 最奥深度 (Z=1.0) による星雲背景パスを BeforeOpaque（3D不透明パス直前・Skybox直後）に提出
    drawManager->SubmitCustomPass(Irufemi::RenderStage::BeforeOpaque, [this, engine, drawManager]() {
        auto dx = engine->GetDirectXCommon();
        if (!dx) {
            return;
        }

        auto cmdList = dx->GetCommandList();
        auto psoManager = engine->GetPSOManager();
        if (!cmdList || !psoManager) {
            return;
        }

        // PreDraw 完了後の現フレームスロットへ定数バッファを安全更新
        const uint32_t frameIndex = dx->GetFrameIndex();
        constantBuffer_.Update(params_, frameIndex);

        // CosmicNebula PSO (CosmicNebula.VS.hlsl + CosmicNebula.PS.hlsl)
        // DepthWrite::Disable (深度テスト有効・書き込み無効) により、自機・ガレキの奥にのみ星雲が描画される
        auto pso = psoManager->GetPSO("CosmicNebula", Irufemi::BlendMode::kBlendModeNormal,
                                      PSOManager::DepthWrite::Disable, PSOManager::CullMode::None);
        if (pso) {
            cmdList->SetPipelineState(pso);
            cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            // register(b6) / RootSlot::Special に定数バッファをバインド
            cmdList->SetGraphicsRootConstantBufferView(static_cast<UINT>(RootSlot::Special),
                                                       constantBuffer_.GetGPUVirtualAddress(frameIndex));

            // GPGPU 流体シミュレーションテクスチャをバインド
            // register(t5) / RootSlot::ShadowMap: 流速場 (Velocity: RG16F)
            // register(t6) / RootSlot::DepthMap: 濃度場 (Density: RGBA16F)
            if (auto fluid = engine->GetFluidSimulation()) {
                cmdList->SetGraphicsRootDescriptorTable(static_cast<UINT>(RootSlot::ShadowMap),
                                                        fluid->GetVelocitySRV());
                cmdList->SetGraphicsRootDescriptorTable(static_cast<UINT>(RootSlot::DepthMap), fluid->GetDensitySRV());
            }

            // SV_VertexID による全画面最奥三角形描画 (3頂点)
            cmdList->DrawInstanced(kFullscreenTriangleVertexCount, 1, 0, 0);

            // 後続の 3D 描画パスのため、上書きした ShadowMap ルートテーブルを復帰
            if (auto* shadowMap = drawManager->GetShadowMap()) {
                cmdList->SetGraphicsRootDescriptorTable(static_cast<UINT>(RootSlot::ShadowMap),
                                                        shadowMap->GetSrvHandle());
            }
        }
    });
}
