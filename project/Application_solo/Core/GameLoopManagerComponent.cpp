#include "Core/GameApplication.h"
#include "Core/GameLoopManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Renderer/Font/FontManager.h"
#include "Framework/Scene/BaseScene.h"
#include "Engine/Irufemi.h"
#include "Scenes/Result/ResultScene.h"

#include "Player/PlayerHealthComponent.h"
#include "Player/PlayerDamageVisualizerComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Platform/Input/InputManager.h"
#include "Input/GameAction.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "Core/AttractDemoManager.h"
#include "Combat/ScoreManagerComponent.h"
#include "UI/ScoreHUDComponent.h"
#include "UI/PlayerStatusHUDComponent.h"
#include "Core/Utility/Log.h"
#include <iostream>

using namespace Irufemi;

GameLoopManagerComponent::~GameLoopManagerComponent() {
    if (auto player = playerObj_.lock()) {
        if (auto health = player->GetComponent<PlayerHealthComponent>()) {
            if (playerDiedListenerId_ != 0) {
                health->RemoveOnPlayerDiedListener(playerDiedListenerId_);
                playerDiedListenerId_ = 0;
            }
            health->SetOnDeathSequenceFinished(nullptr);
        }
        if (auto visualizer = player->GetComponent<PlayerDamageVisualizerComponent>()) {
            visualizer->SetOnDeathSequenceCompleted(nullptr);
        }
    }
    if (auto boss = bossObj_.lock()) {
        if (auto b = boss->GetComponent<BossComponent>()) {
            if (bossDiedListenerId_ != 0) {
                b->RemoveOnBossDiedListener(bossDiedListenerId_);
                bossDiedListenerId_ = 0;
            }
            b->SetOnDeathSequenceFinished(nullptr);
        }
    }
}

void GameLoopManagerComponent::Initialize() {
    state_ = State::Playing;
    playerObj_.reset();
    bossObj_.reset();
    playerDiedListenerId_ = 0;
    bossDiedListenerId_ = 0;

    // 事前キャッシュ: ResultScene で使用するテキストのSDF生成をバックグラウンドで事前に行う
    if (auto engine = GetEngine()) {
        if (auto fm = engine->GetFontManager()) {
            fm->PrecacheText("toro_glitch", L"STAGE CLEAR");
            fm->PrecacheText("toro_glitch", L"GAME OVER");
            fm->PrecacheText("toro_glitch", L"Press SPACE to Return");
        }
    }
}

void GameLoopManagerComponent::Start() {
    BindTargets();

    // インゲーム用 HUD ＆ スコアシステムの自動プロビジョニング
    if (gameObject_) {
        if (auto scene = gameObject_->GetScene()) {
            ScoreManagerComponent::GetOrCreate(scene);
            ScoreHUDComponent::GetOrCreate(scene);
            PlayerStatusHUDComponent::GetOrCreate(scene);
        }
    }
}

bool GameLoopManagerComponent::BindTargets() {
    if (!gameObject_ || !gameObject_->GetScene()) {
        return false;
    }

    auto scene = gameObject_->GetScene();

    if (playerObj_.expired() && !targetPlayerName_.empty()) {
        if (auto playerObj = scene->FindGameObject(targetPlayerName_)) {
            playerObj_ = playerObj;
            if (auto playerHealth = playerObj->GetComponent<PlayerHealthComponent>()) {
                playerDiedListenerId_ = playerHealth->AddOnPlayerDiedListener([this]() { OnPlayerDied(); });
            }
            // 演出責任者（SSOT: PlayerDamageVisualizerComponent）のフェーズ完了コールバックを主軸に接続
            if (auto visualizer = playerObj->GetComponent<PlayerDamageVisualizerComponent>()) {
                visualizer->SetOnDeathSequenceCompleted([this]() { OnDeathSequenceFinished(); });
            } else if (auto playerHealth = playerObj->GetComponent<PlayerHealthComponent>()) {
                playerHealth->SetOnDeathSequenceFinished([this]() { OnDeathSequenceFinished(); });
            }
        }
    }

    if (bossObj_.expired() && !targetBossName_.empty()) {
        if (auto bossObj = scene->FindGameObject(targetBossName_)) {
            if (auto boss = bossObj->GetComponent<BossComponent>()) {
                bossObj_ = bossObj;
                bossDiedListenerId_ = boss->AddOnBossDiedListener([this]() { OnBossDied(); });
                boss->SetOnDeathSequenceFinished([this]() { OnDeathSequenceFinished(); });
            }
        }
    }

    return !playerObj_.expired() && !bossObj_.expired();
}

void GameLoopManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Result Time Scale", &timeScaleAtResult_);
    RegisterProperty("Target Player Name", &targetPlayerName_);
    RegisterProperty("Target Boss Name", &targetBossName_);
}

void GameLoopManagerComponent::Update() {
    if (state_ == State::Playing) {
        if (playerObj_.expired() || bossObj_.expired()) {
            if (auto engine = GetEngine()) {
                float dt = engine->GetRealDeltaTime();
                bindRetryTimer_ += dt;
                if (bindRetryTimer_ >= kBindRetryInterval_) {
                    bindRetryTimer_ = 0.0f;
                    BindTargets();
                }
            }
        }

        // ポーズ画面呼び出しトリガー（ESCキー または ゲームパッド STARTボタン）
        // ※ デモプレイ中（放置デモまたはF8キオスク固定展示）はポーズ画面を呼び出さない
        if (!AttractDemoManager::IsAttractModeActive()) {
            if (auto engine = GetEngine()) {
                if (auto input = engine->GetInputManager()) {
                    bool triggerPause = InputHelper::IsActionPressed(input, GameAction::Pause);
                    if (triggerPause) {
                        if (auto sm = engine->GetSceneManager()) {
                            sm->PushScene(GameScenes::Pause);
                        }
                    }
                }
            }
        }
    }
}

void GameLoopManagerComponent::OnBossDied() {
    if (state_ != State::Playing) {
        return;
    }
    state_ = State::Finished;
    isClear_ = true;
    if (auto player = playerObj_.lock()) {
        if (auto health = player->GetComponent<PlayerHealthComponent>()) {
            health->SetGodMode(true); // ゲームクリア時に被弾しないようにする
        }
        if (auto visualizer = player->GetComponent<PlayerDamageVisualizerComponent>()) {
            visualizer->ResetVisuals(); // クリア時に被弾演出・グリッチを即座にリセット
        }
    }
    if (auto engine = GetEngine()) {
        SoundHelper::Play(GameSE::ResultImpact);
        engine->SetTimeScale(timeScaleAtResult_);
    }
}

void GameLoopManagerComponent::OnPlayerDied() {
    if (state_ != State::Playing) {
        return;
    }
    state_ = State::Finished;
    isClear_ = false;
    if (auto engine = GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            SoundHelper::Play(GameSE::ResultImpact);
            // 死亡の瞬間、BGMを急消音（0.20秒フェード）して爆発前の真空の静寂を際立たせる
            am->FadeCategoryVolume(AudioCategory::BGM, 0.0f, 0.20f);
        }
        engine->SetTimeScale(timeScaleAtResult_);
    }
}

void GameLoopManagerComponent::OnDeathSequenceFinished() {
    if (auto player = playerObj_.lock()) {
        if (auto visualizer = player->GetComponent<PlayerDamageVisualizerComponent>()) {
            visualizer->ResetVisuals(); // リザルト表示前に被弾演出を完全にクリア
        }
    }
    ResultScene::SetIsClear(isClear_);
    if (auto engine = GetEngine()) {
        if (auto sceneManager = engine->GetSceneManager()) {
            sceneManager->PushScene(GameScenes::Result);
        }
    }
}
