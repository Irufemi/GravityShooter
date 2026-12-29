#include "Core/GameApplication.h"
#include <algorithm>
#include <cwctype>

#include <memory>
#include <string>

#include "Engine/Irufemi.h"
#include "Core/Profiler/CpuProfiler.h"
#include "Core/Utility/FileSystem.h"
#include "Resource/AssetCooker.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/ComponentFactory.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "RailMechanics/RailRelativeFollowerComponent.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "Environment/DebrisComponent.h"
#include "Player/TargetableComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Level/WaveManagerComponent.h"
#include "Level/StageIntroDirectorComponent.h"
#include "Level/TutorialDirectorComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Player/PlayerDamageVisualizerComponent.h"
#include "Player/PlayerThrusterVisualizerComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "Combat/EnemySpawnerComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Combat/Boss/BossDamageVisualizerComponent.h"
#include "Combat/Boss/BossDroneComponent.h"
#include "Core/SceneTransitionButtonComponent.h"
#include "Effects/EffectManagerComponent.h"
#include "Environment/EnvironmentManagerComponent.h"
#include "UI/ReticleUIComponent.h"
#include "UI/LockonMarkerUIComponent.h"
#include "UI/ScoreHUDComponent.h"
#include "UI/PlayerStatusHUDComponent.h"
#include "UI/SpotlightFocusUIComponent.h"
#include "UI/TutorialHUDComponent.h"
#include "UI/DebrisPullHintUIComponent.h"
#include "UI/BossStatusHUDComponent.h"
#include "Combat/DroneManagerComponent.h"
#include "Combat/BossBulletManagerComponent.h"
#include "Core/GameLoopManagerComponent.h"
#include "Core/ResultManagerComponent.h"
#include "Combat/EnemyBeamComponent.h"
#include "Combat/EnemyBulletComponent.h"
#include "Combat/EnemyBulletManagerComponent.h"

// エンジン機能
#include "RHI/DirectX12/ShaderManager.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "Core/Utility/JsonUtility.h"
#include "Core/Utility/StringUtility.h"

// UI
#include "UI/LoadingScreen.h"
#include "UI/UISound.h"
#include "Audio/SoundHelper.h"

// シーンのインクルード
#include "Scenes/Title/TitleScene.h"
#include "Scenes/Title/TitleMenuControllerComponent.h"
#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include "Environment/NebulaSeaFloorComponent.h"
#include "Scenes/StageSelect/SelectScene.h"
#include "Scenes/InGame/GameScene.h"
#include "Scenes/InGame/ParticleShowcaseDirectorComponent.h"
#include "Scenes/Pause/PauseScene.h"
#include "Scenes/Options/OptionsScene.h"
#include "Scenes/HowToPlay/HowToPlayScene.h"
#include "Scenes/Benchmark/BenchmarkScene.h"
#include "Core/AttractDemoManager.h"
#include "Framework/Utility/ConsoleCommandSystem.h"

#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
#include "Framework/Scene/DebugScene.h"
#endif
#include "Scenes/Result/ResultScene.h"

#ifdef EditorMode
#include "Core/EditorManager.h"
#include "Inspectors/ComponentEditorRegistry.h"
#include "Editor/WaveManagerComponentEditor.h"
#include "Editor/GravityPlayerComponentEditor.h"
#include "Editor/BossComponentEditor.h"
#endif

using namespace Irufemi;

namespace {
// --- ゲーム固有の定数 ---
const int32_t kClientWidth = 1280;
const int32_t kClientHeight = 720;
const std::wstring kTitle = L"GRAVITY SHOOTER";
const Irufemi::Vector4 kClearColor = {0.08f, 0.03f, 0.02f, 1.0f}; // 退廃的な荒野（ダーク・ラスト）
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
constexpr std::string_view kInitialScene = GameScenes::InGame;
#else
constexpr std::string_view kInitialScene = GameScenes::Title;
#endif

// --- デモモード文字列のパース ---
AttractDemoManager::DemoMode ParseDemoMode(const std::string& modeStr) {
    if (modeStr == "ParticleShowcase") {
        return AttractDemoManager::DemoMode::ParticleShowcase;
    } else if (modeStr == "GameOverShowcase") {
        return AttractDemoManager::DemoMode::GameOverShowcase;
    } else if (modeStr == "TransitionShowcase") {
        return AttractDemoManager::DemoMode::TransitionShowcase;
    } else if (modeStr == "StandardAttract") {
        return AttractDemoManager::DemoMode::StandardAttract;
    }
    return AttractDemoManager::DemoMode::ClearShowcase;
}

// --- シーン登録処理 ---
void RegisterScenes(Irufemi::SceneManager& sm) {
    sm.Register(GameScenes::Title, [] { return std::make_unique<TitleScene>(); });
    sm.Register(GameScenes::Select, [] { return std::make_unique<SelectScene>(); });
    sm.Register(GameScenes::InGame, [] { return std::make_unique<GameScene>(); });
    sm.Register(GameScenes::Tutorial, [] { return std::make_unique<GameScene>(); });
    sm.Register(GameScenes::ParticleShowcase, [] { return std::make_unique<GameScene>(); });
    sm.Register(GameScenes::Pause, [] { return std::make_unique<PauseScene>(); });
    sm.Register(GameScenes::Result, [] { return std::make_unique<ResultScene>(); });

#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    sm.Register(GameScenes::Debug, [] { return std::make_unique<Irufemi::DebugScene>(); });
#endif
    sm.Register(GameScenes::Options, [] { return std::make_unique<OptionsScene>(); });
    sm.Register(GameScenes::HowToPlay, [] { return std::make_unique<HowToPlayScene>(); });
    sm.Register(GameScenes::Benchmark, [] { return std::make_unique<BenchmarkScene>(); });
}

// --- シェーダー登録処理 ---
void RegisterShaders(IrufemiEngine& engine) {
    ShaderCompileOptions options;
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    options.isDebug = true;
#endif
    auto shaderManager = engine.GetDirectXCommon()->GetShaderManager();
    auto psoManager = engine.GetPSOManager();

    // 既存 3D パイプライン ("Object3D": Object3d.VS.hlsl + 5面MRT) を継承し、PS のみ差し替え登録
    auto psEnergyCore = shaderManager->GetOrCompile(L"EnergyCore.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("EnergyCore", "Object3D", psEnergyCore);

    auto psEnergyBeam = shaderManager->GetOrCompile(L"EnergyBeam.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("EnergyBeam", "Object3D", psEnergyBeam);

    auto psLightningCrawl = shaderManager->GetOrCompile(L"LightningCrawl.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("LightningCrawl", "Object3D", psLightningCrawl);

    // ボス撃破演出用: 3D空間ノイズ電流オーバーレイピクセルシェーダー (Object3D 5面MRT継承)
    auto psBossLightning = shaderManager->GetOrCompile(L"BossLightning.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("BossLightning", "Object3D", psBossLightning);

    // 3D空間量子化アーク放電シェーダー
    auto psElectricArc = shaderManager->GetOrCompile(L"ElectricArc.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("ElectricArc", "Object3D", psElectricArc);

    // LockonMarker用シェーダー ("SpriteBatch": SpriteBatch.VS.hlsl + 2D UI設定を継承)
    auto psLuminanceAlpha = shaderManager->GetOrCompile(L"LuminanceAlpha2D.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("LuminanceAlpha2D", "SpriteBatch", psLuminanceAlpha);

    // SDF スポットライトフォーカス用シェーダー ("SpriteForBackBuffer": TopMostPass 用 2D UI設定を継承)
    auto psSpotlightMask = shaderManager->GetOrCompile(L"SpotlightMask.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("SpotlightMask", "SpriteForBackBuffer", psSpotlightMask);

    // CosmicNebula シェーダー (専用VSを持つため通常登録)
    auto vsCosmicNebula = shaderManager->GetOrCompile(L"CosmicNebula.VS.hlsl", options);
    auto psCosmicNebula = shaderManager->GetOrCompile(L"CosmicNebula.PS.hlsl", options);
    psoManager->RegisterShader("CosmicNebula", {{vsCosmicNebula, psCosmicNebula}});

    // NebulaSeaFloor シェーダー (専用VSを持つため通常登録)
    auto vsNebulaSea = shaderManager->GetOrCompile(L"NebulaSeaFloor.VS.hlsl", options);
    auto psNebulaSea = shaderManager->GetOrCompile(L"NebulaSeaFloor.PS.hlsl", options);
    psoManager->RegisterShader("NebulaSeaFloor", {{vsNebulaSea, psNebulaSea}});

    // グラビティ・シフト回避用：不定形局所重力裂け目カスタムポストプロセス ("PostProcessBase" 継承)
    auto psGravityShiftRift = shaderManager->GetOrCompile(L"GravityShiftRift.PS.hlsl", options);
    psoManager->RegisterShaderWithPSOverride("GravityShiftRift", "PostProcessBase", psGravityShiftRift);
}

// --- コンポーネント登録処理 ---
void RegisterComponents() {
    Irufemi::ComponentFactory::Register("RailShooterPlayerComponent", "Game",
                                        []() { return std::make_shared<RailShooterPlayerComponent>(); });
    Irufemi::ComponentFactory::Register("SplineFollowerComponent", "Game",
                                        []() { return std::make_shared<SplineFollowerComponent>(); });
    Irufemi::ComponentFactory::Register("RailRelativeFollowerComponent", "Game",
                                        []() { return std::make_shared<RailRelativeFollowerComponent>(); });
    Irufemi::ComponentFactory::Register("RailShooterEnemyComponent", "Game",
                                        []() { return std::make_shared<RailShooterEnemyComponent>(); });
    Irufemi::ComponentFactory::Register("DebrisComponent", "Game",
                                        []() { return std::make_shared<DebrisComponent>(); });
    Irufemi::ComponentFactory::Register("TargetableComponent", "Game",
                                        []() { return std::make_shared<TargetableComponent>(); });
    Irufemi::ComponentFactory::Register("DebrisManagerComponent", "Game",
                                        []() { return std::make_shared<DebrisManagerComponent>(); });
    Irufemi::ComponentFactory::Register("WaveManagerComponent", "Game",
                                        []() { return std::make_shared<WaveManagerComponent>(); });
    Irufemi::ComponentFactory::Register("StageIntroDirectorComponent", "Game",
                                        []() { return std::make_shared<StageIntroDirectorComponent>(); });
    Irufemi::ComponentFactory::Register("TutorialDirectorComponent", "Game",
                                        []() { return std::make_shared<TutorialDirectorComponent>(); });
    Irufemi::ComponentFactory::Register("EnvironmentManagerComponent", "Game",
                                        []() { return std::make_shared<EnvironmentManagerComponent>(); });
    Irufemi::ComponentFactory::Register("GravityPlayerComponent", "Game",
                                        []() { return std::make_shared<GravityPlayerComponent>(); });
    Irufemi::ComponentFactory::Register("PlayerHealthComponent", "Game",
                                        []() { return std::make_shared<PlayerHealthComponent>(); });
    Irufemi::ComponentFactory::Register("PlayerDamageVisualizerComponent", "Game",
                                        []() { return std::make_shared<PlayerDamageVisualizerComponent>(); });
    Irufemi::ComponentFactory::Register("PlayerThrusterVisualizerComponent", "Game",
                                        []() { return std::make_shared<PlayerThrusterVisualizerComponent>(); });
    Irufemi::ComponentFactory::Register("PlayerTargetingComponent", "Game",
                                        []() { return std::make_shared<PlayerTargetingComponent>(); });
    Irufemi::ComponentFactory::Register("EnemySpawnerComponent", "Game",
                                        []() { return std::make_shared<EnemySpawnerComponent>(); });
    Irufemi::ComponentFactory::Register("BossComponent", "Game", []() { return std::make_shared<BossComponent>(); });
    Irufemi::ComponentFactory::Register("BossDamageVisualizerComponent", "Game",
                                        []() { return std::make_shared<BossDamageVisualizerComponent>(); });
    Irufemi::ComponentFactory::Register("SceneTransitionButtonComponent", "Game",
                                        []() { return std::make_shared<SceneTransitionButtonComponent>(); });
    Irufemi::ComponentFactory::Register("EffectManagerComponent", "Game",
                                        []() { return std::make_shared<EffectManagerComponent>(); });
    Irufemi::ComponentFactory::Register("ReticleUIComponent", "UI",
                                        []() { return std::make_shared<ReticleUIComponent>(); });
    Irufemi::ComponentFactory::Register("LockonMarkerUIComponent", "UI",
                                        []() { return std::make_shared<LockonMarkerUIComponent>(); });
    Irufemi::ComponentFactory::Register("ScoreHUDComponent", "UI",
                                        []() { return std::make_shared<ScoreHUDComponent>(); });
    Irufemi::ComponentFactory::Register("PlayerStatusHUDComponent", "UI",
                                        []() { return std::make_shared<PlayerStatusHUDComponent>(); });
    Irufemi::ComponentFactory::Register("SpotlightFocusUIComponent", "UI",
                                        []() { return std::make_shared<SpotlightFocusUIComponent>(); });
    Irufemi::ComponentFactory::Register("TutorialHUDComponent", "UI",
                                        []() { return std::make_shared<TutorialHUDComponent>(); });
    Irufemi::ComponentFactory::Register("DebrisPullHintUIComponent", "UI",
                                        []() { return std::make_shared<DebrisPullHintUIComponent>(); });
    Irufemi::ComponentFactory::Register("BossStatusHUDComponent", "UI",
                                        []() { return std::make_shared<BossStatusHUDComponent>(); });
    Irufemi::ComponentFactory::Register("BossDroneComponent", "Game",
                                        []() { return std::make_shared<BossDroneComponent>(); });
    Irufemi::ComponentFactory::Register("DroneManagerComponent", "Game",
                                        []() { return std::make_shared<DroneManagerComponent>(); });
    Irufemi::ComponentFactory::Register("BossBulletManagerComponent", "Game",
                                        []() { return std::make_shared<BossBulletManagerComponent>(); });
    Irufemi::ComponentFactory::Register("EnemyBeamComponent", "Game",
                                        []() { return std::make_shared<EnemyBeamComponent>(); });
    Irufemi::ComponentFactory::Register("EnemyBulletComponent", "Game",
                                        []() { return std::make_shared<EnemyBulletComponent>(); });
    Irufemi::ComponentFactory::Register("EnemyBulletManagerComponent", "Game",
                                        []() { return std::make_shared<EnemyBulletManagerComponent>(); });

    Irufemi::ComponentFactory::Register("GameLoopManagerComponent", "Game",
                                        []() { return std::make_shared<GameLoopManagerComponent>(); });
    Irufemi::ComponentFactory::Register("ResultManagerComponent", "Game",
                                        []() { return std::make_shared<ResultManagerComponent>(); });
    Irufemi::ComponentFactory::Register("TitleMenuControllerComponent", "Game",
                                        []() { return std::make_shared<TitleMenuControllerComponent>(); });
    Irufemi::ComponentFactory::Register("TitleCosmicNebulaComponent", "Game",
                                        []() { return std::make_shared<TitleCosmicNebulaComponent>(); });
    Irufemi::ComponentFactory::Register("TitleSceneDirectorComponent", "Game",
                                        []() { return std::make_shared<TitleSceneDirectorComponent>(); });
    Irufemi::ComponentFactory::Register("ParticleShowcaseDirectorComponent", "Game",
                                        []() { return std::make_shared<ParticleShowcaseDirectorComponent>(); });
    Irufemi::ComponentFactory::Register("NebulaSeaFloorComponent", "Environment",
                                        []() { return std::make_shared<NebulaSeaFloorComponent>(); });
}
} // namespace

GameApplication::GameApplication() = default;
GameApplication::~GameApplication() = default;

void GameApplication::Run() {
    // エンジンのインスタンスを生成
    auto engine = std::make_unique<IrufemiEngine>();

#ifdef EditorMode
    // エディタマネージャを拡張として事前登録（Initialize時に初期化される）
    auto editorManager = std::make_shared<EditorManager>();
    engine->AddExtension(editorManager);
#endif

    // デフォルト構成設定（フォールバック用）
    int32_t clientWidth = kClientWidth;
    int32_t clientHeight = kClientHeight;
    std::wstring title = kTitle;
    Irufemi::Vector4 clearColor = kClearColor;
    std::string initialScene = std::string(kInitialScene);

    AttractDemoConfig demoConfig;
    demoConfig.enabledOnStart = false; // デフォルトはOFF
    demoConfig.defaultMode = AttractDemoManager::DemoMode::ClearShowcase;
    demoConfig.enableDevHotkeys = true;

    // 外部設定ファイル（resources/config/app_config.json）の読み込み（FileSystem 起点の絶対パス解決を優先）
    Irufemi::FileSystem::Initialize();
    nlohmann::json appConfigJson;
    const std::string resolvedAppConfig = Irufemi::FileSystem::GetResourcePath("resources/config/app_config.json");
    if (!JsonUtility::LoadFromFile(resolvedAppConfig, appConfigJson) &&
        !JsonUtility::LoadFromFile("resources/config/app_config.json", appConfigJson)) {
        JsonUtility::LoadFromFile("project/Application_solo/resources/config/app_config.json", appConfigJson);
    }

    if (!appConfigJson.is_null() && !appConfigJson.empty()) {
        if (appConfigJson.contains("window")) {
            const auto& wnd = appConfigJson["window"];
            if (wnd.contains("title") && wnd["title"].is_string()) {
                title = ConvertString(wnd["title"].get<std::string>());
            }
            if (wnd.contains("width") && wnd["width"].is_number_integer()) {
                clientWidth = wnd["width"].get<int32_t>();
            }
            if (wnd.contains("height") && wnd["height"].is_number_integer()) {
                clientHeight = wnd["height"].get<int32_t>();
            }
            if (wnd.contains("clearColor")) {
                clearColor = JsonUtility::ToVector4(wnd["clearColor"], clearColor);
            }
        }

        if (appConfigJson.contains("scene")) {
            const auto& scn = appConfigJson["scene"];
            if (scn.contains("initialScene") && scn["initialScene"].is_string()) {
                initialScene = scn["initialScene"].get<std::string>();
            }
        }

        if (appConfigJson.contains("demo")) {
            const auto& demo = appConfigJson["demo"];
            if (demo.contains("enabledOnStart") && demo["enabledOnStart"].is_boolean()) {
                demoConfig.enabledOnStart = demo["enabledOnStart"].get<bool>();
            }
            if (demo.contains("defaultMode") && demo["defaultMode"].is_string()) {
                demoConfig.defaultMode = ParseDemoMode(demo["defaultMode"].get<std::string>());
            }
            if (demo.contains("enableDevHotkeys") && demo["enableDevHotkeys"].is_boolean()) {
                demoConfig.enableDevHotkeys = demo["enableDevHotkeys"].get<bool>();
            }
        }
    }

#ifdef EditorMode
    // エディタモード実行時は、編集・検証作業を阻害しないよう起動時自動デモを強制無効化
    demoConfig.enabledOnStart = false;
#endif

    // コマンドライン引数（-demo / --kiosk / /demo / --benchmark / --profile-load / --cook-assets /
    // -nosplash）による起動モード上書き（大文字小文字非区別・完全トークン一致）
    bool isBenchmarkLaunch = false;
    bool enableLoadProfiling = false;
    bool disableSplashByArg = false;
    if (const wchar_t* cmdLine = GetCommandLineW()) {
        std::vector<std::wstring> normalizedOptions;
        const wchar_t* p = cmdLine;
        while (*p) {
            while (*p == L' ' || *p == L'\t') {
                ++p;
            }
            if (!*p) {
                break;
            }
            std::wstring token;
            bool inQuotes = false;
            while (*p && (inQuotes || (*p != L' ' && *p != L'\t'))) {
                if (*p == L'"') {
                    inQuotes = !inQuotes;
                } else {
                    token.push_back(static_cast<wchar_t>(std::towlower(*p)));
                }
                ++p;
            }
            if (token.starts_with(L"--")) {
                normalizedOptions.push_back(token.substr(2));
            } else if (token.starts_with(L"-") || token.starts_with(L"/")) {
                normalizedOptions.push_back(token.substr(1));
            }
        }

        auto hasOption = [&normalizedOptions](std::wstring_view optionName) {
            return std::find(normalizedOptions.begin(), normalizedOptions.end(), optionName) != normalizedOptions.end();
        };

        if (hasOption(L"cook-assets")) {
#if IRUFEMI_WITH_ASSET_COOKER
            Irufemi::FileSystem::Initialize();
            const bool forceRecook = hasOption(L"force");
            Irufemi::AssetCooker::CookTextures("resources/", forceRecook);
#else
            Irufemi::Log::OutPutLog(std::cerr,
                                    "[GameApplication] --cook-assets is only available in Editor/Development/Debug builds.\n");
#endif
            return;
        }
        if (hasOption(L"nosplash")) {
            disableSplashByArg = true;
        }
        if (hasOption(L"demo") || hasOption(L"kiosk")) {
            demoConfig.enabledOnStart = true;
        }
        if (hasOption(L"profile-load")) {
            enableLoadProfiling = true;
        }
        if (hasOption(L"benchmark")) {
            Irufemi::BenchmarkConfig benchConfig{};
            benchConfig.uncapped = !hasOption(L"benchmark-capped");
            benchConfig.autoExitOnComplete = hasOption(L"benchmark-exit");
            benchConfig.captureTracePerCase = hasOption(L"benchmark-trace");
            BenchmarkScene::ConfigureNextRun(benchConfig);
            initialScene = std::string(GameScenes::Benchmark);
            demoConfig.enabledOnStart = false;
            demoConfig.enableDevHotkeys = false;
            isBenchmarkLaunch = true;
        }
    }

    // 起動時ネイティブスプラッシュ設定
    // - EditorMode: エンジン標準のニュートラルダーク Editor スプラッシュを維持（アプリ層からの浸食を防止）
    // - Benchmark / -nosplash: 計測ノイズ・待機排除のため明示的に無効化
    // - Standalone (Release等): デフォルトは無効（パターンA: 白画面0msで即 LoadingScreen へ）。
    //   app_config.json の "splash" セクションで将来キーアート指定時にパターンBへ切替可能。
    if (isBenchmarkLaunch || disableSplashByArg) {
        Irufemi::BootSplashConfig splashConfig{};
        splashConfig.enabled = false;
        engine->SetBootSplashConfig(splashConfig);
    }
#ifndef EditorMode
    else if (!appConfigJson.is_null() && appConfigJson.contains("splash") && appConfigJson["splash"].is_object()) {
        const auto& spl = appConfigJson["splash"];
        Irufemi::BootSplashConfig splashConfig{};
        splashConfig.enabled = spl.value("enabled", false);
        splashConfig.title = ConvertString(spl.value("title", std::string("GRAVITY SHOOTER")));
        splashConfig.subtitle = ConvertString(spl.value("subtitle", std::string("Initializing...")));
        splashConfig.imagePath = spl.value("imagePath", std::string());
        splashConfig.showProgressBar = spl.value("showProgressBar", false);
        engine->SetBootSplashConfig(splashConfig);
    }
#endif

    // アトラクトデモ＆キオスク固定展示マネージャを拡張として事前登録
    // （ベンチマーク起動時やデモ設定全OFF時は登録自体を省略し、放置遷移・計測ノイズを完全に排除）
    if (!isBenchmarkLaunch && (demoConfig.enabledOnStart || demoConfig.enableDevHotkeys)) {
        engine->AddExtension(std::make_shared<AttractDemoManager>(demoConfig));
    }

    // アプリ固有シェーダー登録コールバックを事前注入（Initialize内のマニフェストプリウォーム＆ホットリロードへ統合）
    engine->SetShaderRegistrar(RegisterShaders);

    // --profile-load 指定時は起動初期化の開始直前から BootLoad セッションを記録（初回シーン準備完了で自動終了）
    if (enableLoadProfiling && !isBenchmarkLaunch) {
        Irufemi::CpuProfiler::GetInstance().BeginSession("BootLoad");
    }

    // エンジンの初期化
    engine->Initialize(title, clientWidth, clientHeight, clearColor);

    // アプリ固有の遷移演出パラメータ・デバッグコンソールクイックコマンドを注入
    if (auto* st = engine->GetSceneTransition()) {
        // タイトル星雲の重力特異点中心 (0.50f, 0.42f) と一致させる
        st->SetGravitySingularityCenter({0.50f, 0.42f});
    }
    if (auto* dc = engine->GetDebugConsole()) {
        dc->RegisterQuickCommand("10,000 Debris", "spawn_debris 10000");
        dc->RegisterQuickCommand("1,000 Debris", "spawn_debris 1000");
        dc->RegisterQuickCommand("Clear Debris", "clear_debris");
    }

    if (enableLoadProfiling && !isBenchmarkLaunch) {
        if (auto* sm = engine->GetSceneManager()) {
            sm->SetLoadProfilingEnabled(true);
        }
    }

#ifdef EditorMode
    // エンジン初期化後にエディタへ登録（OnInitialize内でレジストリが生成されるため）
    if (auto registry = editorManager->GetComponentEditorRegistry()) {
        registry->RegisterEditor<WaveManagerComponent, WaveManagerComponentEditor>();
        registry->RegisterEditor<GravityPlayerComponent, GravityPlayerComponentEditor>();
        registry->RegisterEditor<BossComponent, BossComponentEditor>();
    }
#endif

    // 入力アクション設定（データドリブンバインディング）の読み込み（FileSystem 起点の絶対パス解決を優先）
    if (auto inputManager = engine->GetInputManager()) {
        const std::string resolvedInputActions =
            Irufemi::FileSystem::GetResourcePath("resources/config/input_actions.json");
        if (!inputManager->LoadBindingsFromJson(resolvedInputActions) &&
            !inputManager->LoadBindingsFromJson("resources/config/input_actions.json")) {
            inputManager->LoadBindingsFromJson("project/Application_solo/resources/config/input_actions.json");
        }
    }

    // 独自コンポーネントの登録
    RegisterComponents();
    // UIの登録
    auto loadingScreen = std::make_shared<LoadingScreen>();
    loadingScreen->Initialize(engine.get());
    engine->SetLoadingScreen(loadingScreen);

    // バックグラウンド音声一括ロードの完了を待機（UISound / SoundHelper での二重デコード防止）
    engine->WaitForBootAsyncTasks();

    // UIサウンドシステムの初期化・アセット事前ロード
    {
        IRUFEMI_PROFILE_CATEGORY("Load", "Boot::UISound::Preload");
        UISound::Initialize(engine->GetAudioManager());
        UISound::Preload();
    }

    // ゲームサウンドシステム（データドリブン定義）の初期化・事前ロード
    {
        IRUFEMI_PROFILE_CATEGORY("Load", "Boot::SoundHelper::PreloadAll");
        SoundHelper::Initialize(engine->GetAudioManager());
        SoundHelper::PreloadAll();
    }

    // シーンの登録
    engine->SetSceneRegistrar(RegisterScenes);

    // 対話起動用ベンチマークコマンドの登録（F1コンソール・TelemetryMonitor双方から実行可能）
    IrufemiEngine* rawEngine = engine.get();
    Irufemi::ConsoleCommandSystem::RegisterCommand(
        "run_benchmark",
        "隔離ベンチマークシーンへ遷移してA/B自動計測を実行します。使用法: run_benchmark [uncapped|capped]",
        [rawEngine](const std::vector<std::string>& args) {
            Irufemi::BenchmarkConfig benchConfig{};
            benchConfig.uncapped = true;
            benchConfig.autoExitOnComplete = false;
            if (!args.empty() && args[0] == "capped") {
                benchConfig.uncapped = false;
            }
            BenchmarkScene::ConfigureNextRun(benchConfig);
            if (rawEngine) {
                if (auto* sm = rawEngine->GetSceneManager()) {
                    sm->ChangeTo(GameScenes::Benchmark);
                }
            }
        });

    // 初期シーンの設定
    engine->SetInitialSceneName(initialScene);

    // ゲームループの実行
    engine->Execute();

    UISound::Shutdown();
    Irufemi::ConsoleCommandSystem::UnregisterCommand("run_benchmark");
}
