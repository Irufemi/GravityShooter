#include "UI/LoadingScreen.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Object/2D/Sprite/Sprite.h"
#include "Renderer/Object/2D/Primitive/Primitive2DObject.h"
#include "Renderer/Object/2D/Text/Text.h"
#include "Renderer/System/Core/Object2DResource.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/DrawManager.h"
#include "Renderer/Font/FontManager.h"
#include "Resource/Texture/TextureManager.h"
#include "Core/AttractDemoManager.h"
#include "Core/Math/Math.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace {

// 背景色・描画順
const Irufemi::Vector4 kBgColor = {0.002f, 0.005f, 0.012f, 1.0f};
constexpr int32_t kBgSortingOrder = 0;

// 重力水面膜（Gravitational Veil Surface）
constexpr int32_t kVeilCustomEffectType = 10;
constexpr int32_t kVeilSortingOrder = 10;
constexpr size_t kQuadVertexCount = 4;

// UIレイヤーソート順
constexpr int32_t kLoadingUiSortingOrder = 100;
constexpr int32_t kDemoTextSortingOrder = 200;

// NOW LOADING テキスト
constexpr float kLoadingTextBaseScale = 20.0f;
const Irufemi::Vector3 kLoadingAccentColor = {0.30f, 0.92f, 1.0f};
constexpr float kLoadingTextInitAlpha = 0.95f;
constexpr float kLoadingTextMaxAlpha = 0.92f;
constexpr float kLoadingTextPulseSpeed = 3.0f;
constexpr float kLoadingTextPulseAmplitude = 0.12f;
constexpr float kLoadingTextPulseBase = 0.88f;
constexpr float kLoadingTextOffsetXFromDots = 15.0f;
constexpr float kLoadingTextOffsetYFromDots = 10.0f;

// ローディングドット
const Irufemi::Vector4 kDotInitColor = {0.30f, 0.90f, 1.0f, 1.0f};
constexpr float kDotInitOffsetX = 65.0f;
constexpr float kDotOffsetY = 45.0f;
constexpr float kDotInitSpacing = 20.0f;
constexpr float kDotInitSize = 8.0f;
constexpr float kDotDrawOffsetX = 75.0f;
constexpr float kDotDrawSpacing = 18.0f;
constexpr float kDotDrawSize = 7.0f;
constexpr float kDotWaveSpeed = 4.2f;
constexpr float kDotWavePhaseStep = 0.85f;
constexpr float kDotAlphaMin = 0.20f;
constexpr float kDotAlphaRange = 0.80f;

// アトラクトデモHUD
constexpr float kDemoTextBaseScale = 22.0f;
constexpr float kDemoTextPosY = 36.0f;
constexpr float kDemoBlinkSpeed = 2.8f;
constexpr float kDemoBlinkAlphaMin = 0.30f;
constexpr float kDemoBlinkAlphaRange = 0.55f;
const Irufemi::Vector3 kKioskDemoTextColor = {1.0f, 0.85f, 0.25f};
const Irufemi::Vector3 kAutoDemoTextColor = {0.30f, 0.90f, 1.0f};

} // namespace

LoadingScreen::LoadingScreen() = default;
LoadingScreen::~LoadingScreen() = default;

void LoadingScreen::Finalize() {
    veilResource_.reset();
    for (auto& dot : dots_) {
        dot.reset();
    }
    nowLoadingText_.reset();
    bgSprite_.reset();
    demoText_.reset();
    camera_.reset();
}

void LoadingScreen::Initialize(Irufemi::IrufemiEngine* engine) {
    if (!engine) {
        return;
    }

    camera_ = std::make_shared<Irufemi::Camera>();
    camera_->Initialize(engine->GetGameResolutionWidth(), engine->GetGameResolutionHeight());
    camera_->UpdateMatrix();

    // 2D正射影空間の論理解像度をカメラから動的に取得
    const Irufemi::Vector2 uiRes = camera_->GetOrthographicResolution();
    const float screenW = uiRes.x;
    const float screenH = uiRes.y;

    // 1. 深遠な宇宙空間背景（漆黒ダークスペース）
    bgSprite_ = std::make_unique<Irufemi::Sprite>();
    bgSprite_->SetDrawManagerInstance(engine->GetDrawManager());
    bgSprite_->SetCameraManagerInstance(engine->GetCameraManager());
    bgSprite_->SetTextureManagerInstance(engine->GetTextureManager());
    bgSprite_->Initialize("resources/whiteTexture.png");
    bgSprite_->SetColor(kBgColor); // 移動中の深宇宙
    bgSprite_->SetSize(screenW, screenH);
    bgSprite_->SetAnchor(0.0f, 0.0f);
    bgSprite_->SetPosition(0.0f, 0.0f);
    bgSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    bgSprite_->SetSortingOrder(kBgSortingOrder); // 最背面に設定して水面膜の上書きを防止

    // 2. 重力水面膜（Gravitational Veil Surface）プロシージャルリソースの初期化
    // GPUピクセルシェーダー（customEffectType = 10）により全画面で直接描画
    veilResource_ = std::make_unique<Irufemi::Object2DResource>();
    veilResource_->SetTextureManager(engine->GetTextureManager());

    auto mat = veilResource_->GetMaterialData();
    if (mat) {
        mat->color = {1.0f, 1.0f, 1.0f, 1.0f};
        mat->enableLighting = false;
        mat->hasTexture = false;
        mat->lightingMode = 0; // None
        mat->customEffectType = kVeilCustomEffectType;
        mat->customEffectParam = 0.0f;
        mat->uvTransform = Irufemi::Math::MakeIdentity4x4();
    }

    auto& vList = veilResource_->EditVertexDataList();
    auto& iList = veilResource_->EditIndexDataList();
    vList.resize(kQuadVertexCount);
    // 左上
    vList[0].position = {0.0f, 0.0f, 0.0f, 1.0f};
    vList[0].texcoord = {0.0f, 0.0f};
    vList[0].color = {1.0f, 1.0f, 1.0f, 1.0f};
    // 右上
    vList[1].position = {screenW, 0.0f, 0.0f, 1.0f};
    vList[1].texcoord = {1.0f, 0.0f};
    vList[1].color = {1.0f, 1.0f, 1.0f, 1.0f};
    // 左下
    vList[2].position = {0.0f, screenH, 0.0f, 1.0f};
    vList[2].texcoord = {0.0f, 1.0f};
    vList[2].color = {1.0f, 1.0f, 1.0f, 1.0f};
    // 右下
    vList[3].position = {screenW, screenH, 0.0f, 1.0f};
    vList[3].texcoord = {1.0f, 1.0f};
    vList[3].color = {1.0f, 1.0f, 1.0f, 1.0f};

    iList = {0, 1, 2, 1, 3, 2};

    veilResource_->CreateResource();
    veilResource_->Map();

    // 3. テキスト & UI（初回フレームからグリフ生成待ちラグゼロで描画するため、MSDF アトラスを事前同期キャッシュ）
    if (auto* fontMgr = engine->GetFontManager()) {
        fontMgr->PrecacheTextSync("toro_glitch", L"NOW LOADING");
        fontMgr->PrecacheTextSync("toro_glitch", L"DEMO LOOP | PRESS F8 TO EXIT");
        fontMgr->PrecacheTextSync("toro_glitch", L"AUTO DEMO | PRESS ANY KEY");
    }

    // 初回 Update() で頂点バッファ・ワールド行列を事前確定できるようカメラをフォールバック登録
    if (auto* camMgr = engine->GetCameraManager()) {
        if (!camMgr->GetActiveCamera()) {
            camMgr->AddCamera("LoadingCamera", camera_);
            camMgr->SetActiveCamera("LoadingCamera");
        }
    }

    demoText_ = std::make_unique<Irufemi::Text>();
    demoText_->SetFontManagerInstance(engine->GetFontManager());
    demoText_->SetDrawManagerInstance(engine->GetDrawManager());
    demoText_->SetCameraManagerInstance(engine->GetCameraManager());
    demoText_->Initialize("toro_glitch");
    demoText_->SetAlignment(Irufemi::TextAlignment::Center);
    demoText_->SetBaseScale(kDemoTextBaseScale);
    demoText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    demoText_->SetSortingOrder(kDemoTextSortingOrder);

    nowLoadingText_ = std::make_unique<Irufemi::Text>();
    nowLoadingText_->SetFontManagerInstance(engine->GetFontManager());
    nowLoadingText_->SetDrawManagerInstance(engine->GetDrawManager());
    nowLoadingText_->SetCameraManagerInstance(engine->GetCameraManager());
    nowLoadingText_->Initialize("toro_glitch");
    nowLoadingText_->SetAlignment(Irufemi::TextAlignment::Right);
    nowLoadingText_->SetBaseScale(kLoadingTextBaseScale);
    nowLoadingText_->SetText(L"NOW LOADING");
    nowLoadingText_->SetColor(
        {kLoadingAccentColor.x, kLoadingAccentColor.y, kLoadingAccentColor.z, kLoadingTextInitAlpha});
    nowLoadingText_->SetPosition(screenW - kDotDrawOffsetX - kLoadingTextOffsetXFromDots,
                                 screenH - kDotOffsetY - kLoadingTextOffsetYFromDots);
    nowLoadingText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    nowLoadingText_->SetSortingOrder(kLoadingUiSortingOrder);
    nowLoadingText_->Update(); // 初回描画前に頂点・インデックスバッファを事前確定

    for (size_t i = 0; i < dots_.size(); ++i) {
        dots_[i] = std::make_unique<Irufemi::Primitive2DObject>();
        dots_[i]->Initialize(Irufemi::Primitive2DType::Circle, "resources/whiteTexture.png");
        dots_[i]->SetColor(kDotInitColor);
        dots_[i]->SetPivot({0.5f, 0.5f});
        float baseX = screenW - kDotInitOffsetX;
        float baseY = screenH - kDotOffsetY;
        dots_[i]->SetPosition(Irufemi::Vector3{baseX + static_cast<float>(i) * kDotInitSpacing, baseY, 0.0f});
        dots_[i]->SetSize({kDotInitSize, kDotInitSize});
        dots_[i]->SetLayer(Irufemi::UILayer::SystemOverlay);
        dots_[i]->SetSortingOrder(kLoadingUiSortingOrder);
    }
}

void LoadingScreen::Update(float deltaTime) {
    animationTimer_ += deltaTime;

    if (camera_) {
        camera_->Update();
    }
    if (bgSprite_) {
        bgSprite_->Update();
    }

    if (nowLoadingText_) {
        float pulse =
            std::sin(animationTimer_ * kLoadingTextPulseSpeed) * kLoadingTextPulseAmplitude + kLoadingTextPulseBase;
        nowLoadingText_->SetColor({kLoadingAccentColor.x * pulse, kLoadingAccentColor.y * pulse, kLoadingAccentColor.z,
                                   kLoadingTextMaxAlpha * masterAlpha_});
        nowLoadingText_->Update();
    }

    // ドットの波打つアルファウェーブ
    for (size_t i = 0; i < dots_.size(); ++i) {
        if (dots_[i]) {
            float wave =
                std::sin(animationTimer_ * kDotWaveSpeed - static_cast<float>(i) * kDotWavePhaseStep) * 0.5f + 0.5f;
            float dAlpha = (kDotAlphaMin + wave * kDotAlphaRange) * masterAlpha_;
            dots_[i]->SetColor({kLoadingAccentColor.x, kLoadingAccentColor.y, kLoadingAccentColor.z, dAlpha});
            dots_[i]->Update();
        }
    }

    // アトラクトデモHUD
    if (AttractDemoManager::IsAttractModeActive() && demoText_) {
        demoBlinkTimer_ += deltaTime * kDemoBlinkSpeed;
        float pulse = std::sin(demoBlinkTimer_) * 0.5f + 0.5f;
        float blinkAlpha = (kDemoBlinkAlphaMin + pulse * kDemoBlinkAlphaRange) * masterAlpha_;

        if (AttractDemoManager::IsKioskModeActive()) {
            if (demoText_->GetText() != L"DEMO LOOP   |   PRESS F8 TO EXIT") {
                demoText_->SetText(L"DEMO LOOP   |   PRESS F8 TO EXIT");
            }
            demoText_->SetColor({kKioskDemoTextColor.x, kKioskDemoTextColor.y, kKioskDemoTextColor.z, blinkAlpha});
        } else {
            if (demoText_->GetText() != L"AUTO DEMO   |   PRESS ANY KEY") {
                demoText_->SetText(L"AUTO DEMO   |   PRESS ANY KEY");
            }
            demoText_->SetColor({kAutoDemoTextColor.x, kAutoDemoTextColor.y, kAutoDemoTextColor.z, blinkAlpha});
        }
        demoText_->Update();
    }
}

void LoadingScreen::Draw(Irufemi::IrufemiEngine* engine) {
    if (!engine) {
        return;
    }

    // 0. シーン遷移によるCameraManager空洞化の補填（2D描画の安全保障）
    if (auto camMgr = engine->GetCameraManager()) {
        if (!camMgr->GetActiveCamera()) {
            camMgr->AddCamera("LoadingCamera", camera_);
            camMgr->SetActiveCamera("LoadingCamera");
        }
    }

    // 2D正射影空間の論理解像度をカメラから動的に取得
    const Irufemi::Vector2 uiRes = camera_ ? camera_->GetOrthographicResolution() : engine->GetUIResolution();
    const float screenW = uiRes.x;
    const float screenH = uiRes.y;

    // 1. 深遠な宇宙空間背景（漆黒ダークスペース）
    engine->SetBlend(Irufemi::BlendMode::kBlendModeNormal);
    if (bgSprite_) {
        bgSprite_->SetColor({kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w * masterAlpha_});
        bgSprite_->SetSize(screenW, screenH);
        bgSprite_->Draw();
    }

    // 2. 重力水面膜（Gravitational Veil Surface）プロシージャル描画
    // GPUピクセルシェーダー（customEffectType = 10）により全画面で滑らかに流動
    if (veilResource_) {
        auto* mat = veilResource_->GetMaterialData();
        if (mat) {
            mat->customEffectType = kVeilCustomEffectType;
            mat->customEffectParam = animationTimer_;
            mat->color = {1.0f, 1.0f, 1.0f, masterAlpha_};
        }

        // 画面解像度追従
        auto& vList = veilResource_->EditVertexDataList();
        if (vList.size() == kQuadVertexCount) {
            vList[1].position.x = screenW;
            vList[2].position.y = screenH;
            vList[3].position.x = screenW;
            vList[3].position.y = screenH;
        }

        engine->SetBlend(Irufemi::BlendMode::kBlendModeNormal);
        veilResource_->UpdateTransform(*camera_);
        veilResource_->SyncBeforeDraw();
        engine->GetDrawManager()->SubmitTopMostSprite(veilResource_.get(), kVeilSortingOrder,
                                                      Irufemi::UILayer::SystemOverlay);
    }

    // 3. 右下 NOW LOADING テキスト ＆ ウェーブドット
    engine->SetBlend(Irufemi::BlendMode::kBlendModeNormal);
    const float dotBaseX = screenW - kDotDrawOffsetX;
    const float dotBaseY = screenH - kDotOffsetY;

    if (nowLoadingText_) {
        nowLoadingText_->SetPosition(dotBaseX - kLoadingTextOffsetXFromDots, dotBaseY - kLoadingTextOffsetYFromDots);
        nowLoadingText_->Draw();
    }

    for (size_t i = 0; i < dots_.size(); ++i) {
        if (dots_[i]) {
            dots_[i]->SetSize({kDotDrawSize, kDotDrawSize});
            dots_[i]->SetPosition(Irufemi::Vector3{dotBaseX + static_cast<float>(i) * kDotDrawSpacing, dotBaseY, 0.0f});
            dots_[i]->Draw();
        }
    }

    // 4. アトラクトデモHUD（画面上部中央へ配置）
    if (AttractDemoManager::IsAttractModeActive() && demoText_) {
        demoText_->SetPosition(screenW * 0.5f, kDemoTextPosY);
        demoText_->Draw();
    }
}

void LoadingScreen::OnDrawLoadingScreen(Irufemi::IrufemiEngine* engine, float deltaTime) {
    // シーン遷移直後（CameraManager空洞化）でも初回フレームから確実に2D正射影行列を同期
    if (engine) {
        if (auto camMgr = engine->GetCameraManager()) {
            if (!camMgr->GetActiveCamera()) {
                camMgr->AddCamera("LoadingCamera", camera_);
                camMgr->SetActiveCamera("LoadingCamera");
            }
        }
    }
    Update(deltaTime);
    Draw(engine);
}
