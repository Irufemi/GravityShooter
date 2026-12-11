#include "Player/GravityPlayerComponent.h"
#include <cstdint>
#include "Player/PlayerHealthComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Input/GameAction.h"
#include "Input/PlayerCommands.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Framework/Component/Effect/VoxelParticleComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "Framework/Scene/SceneManager.h"
#include "Effects/EffectManagerComponent.h"
#include "Environment/DebrisComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Platform/Input/Mouse.h"
#include "Core/Math/Random/Random.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Core/Math/MathFunction.h"
#include "Physics/CollisionManager.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Combat/IShieldHolder.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"
#include "Core/AttractDemoManager.h"
#include <algorithm>
#include <cmath>
#include "Core/Utility/Log.h"
#include <iostream>
#include "Framework/Component/Effect/ScreenEffectComponent.h"
#include "Core/Utility/JsonUtility.h"
#include "Combat/ScoreManagerComponent.h"
#include "Audio/SoundHelper.h"
#include "Framework/Component/Logic/AnimatorComponent.h"
#include "Framework/Component/Utility/LifetimeComponent.h"
#include "Resource/Model/Data/BoneMask.h"
#include "Resource/Model/AnimationManager.h"
#include <functional>

namespace {
// エディタ・インスペクタ用パラメータ範囲
constexpr float kPullRadiusRangeMin = 10.0f;
constexpr float kPullRadiusRangeMax = 500.0f;
constexpr float kThrowIntervalRangeMin = 0.05f;
constexpr float kThrowIntervalRangeMax = 1.0f;
constexpr float kOrbitRadiusMinRangeMin = 0.5f;
constexpr float kOrbitRadiusMinRangeMax = 10.0f;
constexpr float kOrbitRadiusMaxRangeMin = 1.0f;
constexpr float kOrbitRadiusMaxRangeMax = 20.0f;

// アニメーション制御定数
constexpr uint32_t kBaseAnimLayer = 0;
constexpr uint32_t kUpperBodyAnimLayer = 1;
constexpr float kThrowAnimFadeDuration = 0.05f;
constexpr float kThrowAnimStartTime = 0.60f;
constexpr float kDryFireAnimSpeed = 1.4f;
constexpr float kThrowAnimSpeed = 1.2f;
constexpr float kRapidThrowAnimFadeDuration = 0.04f;
constexpr float kRapidThrowAnimStartTime = 0.65f;
constexpr float kRapidThrowAnimSpeed = 1.35f;

// ロックオン・引き寄せ・投擲定数
constexpr size_t kMinLockOnCount = 1;
constexpr float kEmergencyForwardDistance = 18.0f;
constexpr float kEmergencySearchRadiusBonus = 20.0f;
constexpr float kMinThrowDirectionLength = 0.001f;

// ポップアップ・VFX・カメラシェイク定数
constexpr float kMaxStockPopupDuration = 0.65f;
constexpr float kNoDebrisPopupDuration = 0.55f;
const Irufemi::Vector2 kFallbackScreenUV{0.5f, 0.55f};
constexpr float kMinProjectionW = 0.001f;
constexpr float kScreenUVMin = 0.05f;
constexpr float kScreenUVMax = 0.95f;
constexpr float kFallbackPulseLifetime = 0.35f;
constexpr float kRecoilShakeIntensity = 0.08f;
constexpr int32_t kRecoilShakeFrames = 4;
constexpr float kRecoilShakeFrequency = 24.0f;
} // namespace

void GravityPlayerComponent::LoadStatusFromJson() {
    // 保持上限・吸引半径・連射間隔などのゲームバランス値を JSON からデータ駆動で読み込む
    if (statusDataPath_.empty()) {
        return;
    }

    nlohmann::json j;
    if (!Irufemi::JsonUtility::LoadFromFile(statusDataPath_, j)) {
        Irufemi::Log::OutPutLog(std::cerr, "[GravityPlayer] Failed to load status: " + statusDataPath_ + "\n");
        return;
    }

    if (j.contains("maxOrbitCount")) {
        maxOrbitCount_ = j["maxOrbitCount"].get<int32_t>();
    }
    if (j.contains("pullRadius")) {
        pullRadius_ = j["pullRadius"].get<float>();
    }
    if (j.contains("throwInterval")) {
        throwInterval_ = j["throwInterval"].get<float>();
    }
    if (j.contains("orbitRadiusMin")) {
        orbitRadiusMin_ = j["orbitRadiusMin"].get<float>();
    }
    if (j.contains("orbitRadiusMax")) {
        orbitRadiusMax_ = j["orbitRadiusMax"].get<float>();
    }
}

void GravityPlayerComponent::AbsorbOrbitingDebrisToSingularity() {
    for (auto& debrisObj : orbitingDebris_) {
        if (!debrisObj) {
            continue;
        }
        debrisObj->SetIsActive(false);
    }
    orbitingDebris_.clear();
}

void GravityPlayerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Status Data Path", &statusDataPath_);
    RegisterProperty("Max Orbit Count", &maxOrbitCount_);
    RegisterPropertyRange("Pull Radius", &pullRadius_, kPullRadiusRangeMin, kPullRadiusRangeMax);
    RegisterPropertyRange("Throw Interval", &throwInterval_, kThrowIntervalRangeMin, kThrowIntervalRangeMax);
    RegisterPropertyRange("Orbit Radius Min", &orbitRadiusMin_, kOrbitRadiusMinRangeMin, kOrbitRadiusMinRangeMax);
    RegisterPropertyRange("Orbit Radius Max", &orbitRadiusMax_, kOrbitRadiusMaxRangeMin, kOrbitRadiusMaxRangeMax);
    RegisterProperty("No Lock Throw Dist", &noLockThrowDistance_);
    RegisterProperty("Orbit Angle Max", &orbitAngleRandomMax_);
}

void GravityPlayerComponent::Initialize() {
    LoadStatusFromJson();

    orbitingDebris_.clear();
    isThrowing_ = false;
    throwTimer_ = 0.0f;
}

void GravityPlayerComponent::Start() {
    if (!gameObject_) {
        return;
    }
    targetingComp_ = gameObject_->GetComponent<PlayerTargetingComponent>();
    healthComp_ = gameObject_->GetComponent<PlayerHealthComponent>();
    railPlayerComp_ = gameObject_->GetComponent<RailShooterPlayerComponent>();

    auto scene = gameObject_->GetScene();
    if (scene) {
        debrisManagerObj_ = scene->FindGameObject("DebrisManager");
        mainCameraObj_ = scene->FindGameObject("MainCamera");
    }

    // --- 人型自機のレイヤードアニメーション＆姿勢補正セットアップ ---
    animatorComp_ = gameObject_->GetComponent<Irufemi::AnimatorComponent>();
    if (animatorComp_) {
        // 1. レイヤー0（ベース飛行姿勢）を再生
        animatorComp_->PlayLayer(kBaseAnimLayer, "resources/model/PlayerCharacter/Flying.gltf", true, 0.0f);
        isHumanoidInitialized_ = true;

        // 2. 投擲モーション（Standing 1H Magic Attack 01.gltf）を事前にプリロードして初回入力スパイクを解消
        if (auto engine = GetEngine()) {
            if (auto animMgr = engine->GetAnimationManager()) {
                animMgr->LoadAnimationFile("resources/model/PlayerCharacter/Standing 1H Magic Attack 01.gltf");
            }
        }
    }
}

void GravityPlayerComponent::Update() {
    if (healthComp_ && healthComp_->IsDead()) {
        return;
    }

    // 人型レイヤードアニメーションのマスク遅延初期化（非同期モデルロード完了待ち）
    // UE5 Upper Body Blend 準拠: Spine1（上半身全体）からマスクを生成し、左腕は飛行姿勢維持のため除外
    if (!isHumanoidMaskInitialized_ && animatorComp_) {
        if (auto skinnedRenderer = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
            if (auto rawObj = skinnedRenderer->GetRawObject()) {
                if (const auto* skeletonData = rawObj->GetSkeletonData()) {
                    auto upperBodyMask = Irufemi::BoneMask::CreateBranchMask(*skeletonData, "mixamorig:Spine1", 1.0f);
                    auto leftArmMask =
                        Irufemi::BoneMask::CreateBranchMask(*skeletonData, "mixamorig:LeftShoulder", 1.0f);
                    for (size_t i = 0; i < upperBodyMask.boneWeights.size(); ++i) {
                        if (leftArmMask.GetWeight(i) > 0.0f) {
                            upperBodyMask.SetWeight(i, 0.0f); // 左腕はLayer 0（飛行滑空姿勢）を100%維持
                        }
                    }
                    animatorComp_->SetLayerMask(kUpperBodyAnimLayer, upperBodyMask);
                    isHumanoidMaskInitialized_ = true;
                    Irufemi::Log::OutPutLog(
                        std::cout, "[GravityPlayer] Layer 1 upperBodyMask (Spine1) initialized successfully.\n");
                }
            }
        }
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float dt = engine->GetGameDeltaTime();
    if (dt <= 0.0f) {
        return;
    }

    // 無効になったガレキを除外 (C++20 std::erase_if による一括クリーンアップ)
    std::erase_if(orbitingDebris_, [](const std::shared_ptr<Irufemi::GameObject>& obj) {
        if (!obj || !obj->GetIsActive()) {
            return true;
        }
        auto comp = obj->GetComponent<DebrisComponent>();
        return !comp || (comp->GetState() != DebrisState::Orbiting && comp->GetState() != DebrisState::Pulled);
    });

    if (isThrowing_) {
        UpdateThrowing();
    } else if (!AttractDemoManager::IsAttractModeActive() && (!railPlayerComp_ || railPlayerComp_->IsInputEnabled())) {
        if (targetingComp_) {
            size_t maxLockOn = orbitingDebris_.size();
            if (maxLockOn == 0) {
                maxLockOn = kMinLockOnCount;
            }
            targetingComp_->SetMaxLockonCount(maxLockOn);
        }
        HandlePullInput();
        HandleMarkInput();
        HandleThrowInput();
    }
}

void GravityPlayerComponent::ExecuteCommand(IPlayerCommand& command) {
    // Command パターン経由でアクションを実行し、入力検知（Handle*）と実処理（Execute*）を疎結合に分離する
    command.Execute(this);
}

void GravityPlayerComponent::HandlePullInput() {
    if (!isPullEnabled_) {
        pullHoldTimer_ = 0.0f;
        return;
    }
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input) {
        return;
    }

    // 単押しで即時1個捕捉、長押し中は 0.22秒 の重厚なリズムで連続捕縛
    if (InputHelper::IsActionPressed(input, GameAction::Pull)) {
        pullHoldTimer_ = 0.0f;
        PullDebrisCommand command;
        ExecuteCommand(command);
    } else if (InputHelper::IsActionDown(input, GameAction::Pull)) {
        pullHoldTimer_ += engine->GetGameDeltaTime();
        if (pullHoldTimer_ >= kPullHoldInterval_) {
            pullHoldTimer_ -= kPullHoldInterval_;
            PullDebrisCommand command;
            ExecuteCommand(command);
        }
    } else {
        pullHoldTimer_ = 0.0f;
    }
}

void GravityPlayerComponent::ExecutePullAction() {
    // 引き寄せアクション本体:
    // 優先順位 1) ロックオン/ホバー中のボスシールド強奪（IShieldHolder経由で生成・破棄ゼロ移籍）
    // 優先順位 2) 周囲の浮遊ガレキを SSOT 選定関数で1個抽出・Promote
    // 優先順位 3) 周囲にガレキが無く所持数ゼロの場合は前方18mへ緊急生成（ゼロ弾薬フェイルセーフ）
    if (static_cast<int32_t>(orbitingDebris_.size()) >= maxOrbitCount_) {
        return;
    }

    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    // 1. ロックオン済み、またはホバー中のターゲットを取得
    std::shared_ptr<Irufemi::GameObject> targetToSteal = nullptr;
    bool isQueuedTarget = false;

    if (targetingComp_) {
        // A. まずは手動ロックオン済みのキューをチェック
        auto& targets = targetingComp_->GetQueuedTargets();
        for (auto& t : targets) {
            if (!t) {
                continue;
            }
            if (auto debrisComp = t->GetComponent<DebrisComponent>()) {
                if (debrisComp->GetState() == DebrisState::BossOrbiting) {
                    targetToSteal = t;
                    isQueuedTarget = true;
                    break; // 1つだけ奪う
                }
            }
        }

        // B. 手動ロックが無い場合、現在ホバー中のシールドをチェック
        if (!targetToSteal) {
            auto hover = targetingComp_->GetHoverTarget();
            if (hover) {
                if (auto debrisComp = hover->GetComponent<DebrisComponent>()) {
                    if (debrisComp->GetState() == DebrisState::BossOrbiting) {
                        targetToSteal = hover;
                    }
                }
            }
        }
    }

    // 2. ターゲットが見つかった場合、シールド保持アクター（ボス／シールド敵）からシールドを強奪する
    //    IShieldHolder インターフェース経由で解除するため、ボス本体へ直接依存せず雑魚シールド敵にも対応できる。
    //    実体化済みの GameObject をそのまま Pulled 状態へ切り替えるため、新規生成・Promote コストはゼロ。
    if (targetToSteal) {
        auto debrisComp = targetToSteal->GetComponent<DebrisComponent>();
        if (auto holderTarget = debrisComp->GetTarget().lock()) {
            if (auto shieldHolder = holderTarget->GetComponentByInterface<IShieldHolder>()) {
                shieldHolder->RemoveShield(targetToSteal);
            }
        }

        debrisComp->SetState(DebrisState::Pulled);
        debrisComp->SetTarget(gameObject_->shared_from_this());
        debrisComp->SetOrbitParams(Irufemi::Random::GeneratorFloat(0.0f, orbitAngleRandomMax_),
                                   Irufemi::Random::GeneratorFloat(orbitRadiusMin_, orbitRadiusMax_));
        orbitingDebris_.push_back(targetToSteal);

        // キューにあったものを奪った場合は、手動ロックを解除する
        if (isQueuedTarget) {
            targetingComp_->ClearTargets();
        }

        // 【Juice】シールド強奪の重力波ディストーション・満タン通知
        // TODO: シールド強奪専用のSEアセット（se_shield_steal.mp3 等）を用意して接続する
        if (onPullSucceededCallback_) {
            onPullSucceededCallback_(static_cast<int32_t>(orbitingDebris_.size()), true);
        }
        if (static_cast<int32_t>(orbitingDebris_.size()) >= maxOrbitCount_) {
            if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
                scoreMgr->TriggerPopup(CombatPopupType::MaxStock, 0, kMaxStockPopupDuration);
            }
        }
        PlayRightHandGravityPulse();
        return; // ボスから奪った場合はフリーガレキは吸わない
    }

    bool pulledDebris = false;
    if (auto debrisManagerObj = debrisManagerObj_.lock()) {
        if (auto debrisManager = debrisManagerObj->GetComponent<DebrisManagerComponent>()) {
            // SSOT選定関数（視界内・中央寄り・手前優先）により、ガイド表示と100%同一のガレキを抽出
            PullCandidateInfo candidate =
                debrisManager->SelectBestPullCandidate(transform->GetWorldPosition(), pullRadius_);
            auto debrisObj =
                candidate.isValid ? debrisManager->ExtractCandidate(candidate, transform->GetWorldPosition()) : nullptr;

            // 【ゼロ弾薬フェイルセーフ (Failsafe Fallback)】
            // 周囲に浮遊ガレキが無く、自機の所持弾数もゼロの場合、自機前方に緊急ガレキを生成して即座に引き寄せる
            if (!debrisObj && orbitingDebris_.empty()) {
                Irufemi::Vector3 forward = transform->GetWorldForward();
                Irufemi::Vector3 emergencyPos = transform->GetWorldPosition() + forward * kEmergencyForwardDistance;
                debrisManager->SpawnDebrisAt(emergencyPos, 1.0f);
                PullCandidateInfo emergencyCandidate = debrisManager->SelectBestPullCandidate(
                    transform->GetWorldPosition(), pullRadius_ + kEmergencySearchRadiusBonus);
                debrisObj = emergencyCandidate.isValid
                                ? debrisManager->ExtractCandidate(emergencyCandidate, transform->GetWorldPosition())
                                : nullptr;
            }

            if (debrisObj) {
                if (auto debrisComp = debrisObj->GetComponent<DebrisComponent>()) {
                    debrisComp->SetState(DebrisState::Pulled);
                    debrisComp->SetTarget(gameObject_->shared_from_this());
                    debrisComp->SetOrbitParams(Irufemi::Random::GeneratorFloat(0.0f, orbitAngleRandomMax_),
                                               Irufemi::Random::GeneratorFloat(orbitRadiusMin_, orbitRadiusMax_));
                    orbitingDebris_.push_back(debrisObj);
                    pulledDebris = true;

                    // 【Juice】最大保持数に達した瞬間に MAX STOCK! 通知
                    if (static_cast<int32_t>(orbitingDebris_.size()) >= maxOrbitCount_) {
                        if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
                            scoreMgr->TriggerPopup(CombatPopupType::MaxStock, 0, kMaxStockPopupDuration);
                        }
                    }
                }
            }
        }
    }

    // 引き寄せ成功時のコールバック ＆ 右手パルスを発火（局所重力歪曲波紋は回収完了時にガレキ位置で発火）
    if (pulledDebris) {
        // TODO: ガレキ引き寄せ専用の短尺SEアセット（se_gravity_pull.mp3 等、0.25s前後）を用意して接続する
        if (onPullSucceededCallback_) {
            onPullSucceededCallback_(static_cast<int32_t>(orbitingDebris_.size()), false);
        }
        PlayRightHandGravityPulse();
    }
}

void GravityPlayerComponent::HandleMarkInput() {
    if (!isMarkEnabled_ || !targetingComp_) {
        return;
    }
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input) {
        return;
    }

    // ロックオン解除アクション（手動解除時のみキャンセルSEを再生）
    if (InputHelper::IsActionDown(input, GameAction::ClearLock)) {
        targetingComp_->ClearTargets(true);
    }

    // ロックオンマーキング入力検知 ➔ Command オブジェクトをディスパッチ
    if (InputHelper::IsActionPressed(input, GameAction::LockOn)) {
        MarkTargetCommand command;
        ExecuteCommand(command);
    }
}

void GravityPlayerComponent::ExecuteMarkAction() {
    if (!targetingComp_) {
        return;
    }
    size_t maxLockOn = orbitingDebris_.size();
    if (maxLockOn == 0) {
        maxLockOn = kMinLockOnCount; // シールド奪取用に最低1つはロック許可
    }
    targetingComp_->MarkTarget(maxLockOn);
}

void GravityPlayerComponent::HandleThrowInput() {
    if (!isThrowEnabled_) {
        return;
    }
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input) {
        return;
    }

    // ガレキ射出入力検知 ➔ Command オブジェクトをディスパッチ
    if (InputHelper::IsActionPressed(input, GameAction::Fire)) {
        ThrowDebrisCommand command;
        ExecuteCommand(command);
    }
}

void GravityPlayerComponent::ExecuteThrowAction() {
    // 投擲シーケンス開始:
    // ロックオン済みなら min(所持数, ロック数) 発を連続射出、ノーロックなら照準点へ1発だけ射出する。
    if (orbitingDebris_.empty()) {
        // 【Juice】弾切れ空撃ち警告ポップ＆SE
        if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
            scoreMgr->TriggerPopup(CombatPopupType::NoDebris, 0, kNoDebrisPopupDuration);
        }
        SoundHelper::Play(GameSE::HudSnap);

        // ガレキ未保持の空撃ち時でも、入力リアクションとして右腕を素早く払うジェスチャーを再生
        if (animatorComp_ && !animatorComp_->IsLayerPlaying(kUpperBodyAnimLayer)) {
            animatorComp_->PlayLayer(kUpperBodyAnimLayer,
                                     "resources/model/PlayerCharacter/Standing 1H Magic Attack 01.gltf", false,
                                     kThrowAnimFadeDuration, kThrowAnimStartTime, kDryFireAnimSpeed);
        }
        return;
    }

    size_t lockonCount = targetingComp_ ? targetingComp_->GetQueuedTargets().size() : 0;

    if (lockonCount > 0) {
        // ロックオンしている場合は、ターゲットの数だけ発射する
        throwRemainingCount_ = static_cast<int32_t>((std::min)(orbitingDebris_.size(), lockonCount));
    } else {
        // ノーロック時は1発だけ撃つ
        throwRemainingCount_ = 1;
    }

    isThrowing_ = true;
    isFirstThrowShot_ = true;
    throwTimer_ = throwInterval_; // 即座に1発目を撃つため
    if (onThrowStartedCallback_) {
        onThrowStartedCallback_(static_cast<int32_t>(lockonCount), throwRemainingCount_);
    }

    // 人型アニメーション連動: 胸と右腕を前方に力強く突き出す投擲キメポーズをレイヤー1でオーバーレイ再生
    // 振り出し（0.60秒）から適正速度（1.2倍速）で再生し、突き出しインパクトポーズをプレイヤーに確実に視認させる
    if (animatorComp_) {
        animatorComp_->PlayLayer(kUpperBodyAnimLayer,
                                 "resources/model/PlayerCharacter/Standing 1H Magic Attack 01.gltf", false,
                                 kThrowAnimFadeDuration, kThrowAnimStartTime, kThrowAnimSpeed);
    }
}

void GravityPlayerComponent::UpdateThrowing() {
    // 連射タイマーに従い、保持中のガレキを1発ずつ Thrown 状態へ遷移させて射出する。
    // 発射元（OwnerObject）を設定することで、射出直後の自機自身との誤衝突を防止している。
    if (throwRemainingCount_ <= 0 || orbitingDebris_.empty()) {
        isThrowing_ = false;
        if (targetingComp_) {
            targetingComp_->ClearTargets(); // 弾切れ・または予定数撃ち切りでマークをクリア
        }
        return;
    }

    auto engine = GetEngine();
    if (engine) {
        throwTimer_ += engine->GetGameDeltaTime();
    }

    if (throwTimer_ >= throwInterval_) {
        throwTimer_ = 0.0f;
        throwRemainingCount_--;

        auto debris = orbitingDebris_.back();
        orbitingDebris_.pop_back();

        if (debris) {
            auto comp = debris->GetComponent<DebrisComponent>();
            if (comp) {
                std::shared_ptr<Irufemi::GameObject> throwTarget = nullptr;
                if (targetingComp_) {
                    throwTarget = targetingComp_->PopTarget();
                }

                comp->SetOwnerObject(gameObject_->shared_from_this());
                comp->SetState(DebrisState::Thrown);
                // TODO: 瓦礫射出専用の短尺SEを用意できたら再生を追加する

                // 【Juice】右手ボーンソケットからの重力パルス放出・軽快リコイルシェイク・連射モーション再同期
                PlayRightHandGravityPulse();
                TriggerThrowRecoilShake();
                if (!isFirstThrowShot_ && animatorComp_) {
                    animatorComp_->PlayLayer(
                        kUpperBodyAnimLayer, "resources/model/PlayerCharacter/Standing 1H Magic Attack 01.gltf", false,
                        kRapidThrowAnimFadeDuration, kRapidThrowAnimStartTime, kRapidThrowAnimSpeed);
                }
                isFirstThrowShot_ = false;

                Irufemi::Vector3 debrisPos = debris->GetComponent<Irufemi::TransformComponent>()->GetWorldPosition();

                if (throwTarget && throwTarget->GetIsActive()) {
                    comp->SetTarget(throwTarget);
                    // 射出初速ベクトルをターゲット方向へ正しく確立
                    if (auto tt = throwTarget->GetComponent<Irufemi::TransformComponent>()) {
                        Irufemi::Vector3 diff = Irufemi::Math::Subtract(tt->GetWorldPosition(), debrisPos);
                        float len = Irufemi::Math::Length(diff);
                        if (len > kMinThrowDirectionLength) {
                            comp->SetThrowDirection({diff.x / len, diff.y / len, diff.z / len});
                        }
                    }
                } else {
                    comp->SetTarget(std::weak_ptr<Irufemi::GameObject>());

                    if (throwTarget) {
                        // ターゲットはいたが死んでいた場合、その死んだ座標へ直進させる
                        Irufemi::Vector3 deadPos =
                            throwTarget->GetComponent<Irufemi::TransformComponent>()->GetWorldPosition();
                        Irufemi::Vector3 throwDir =
                            Irufemi::Math::Normalize(Irufemi::Math::Subtract(deadPos, debrisPos));
                        comp->SetThrowDirection(throwDir);
                    } else {
                        // 完全なノーロック時の場合、照準点（マウスカーソル位置へのレイキャスト）へ投擲
                        Irufemi::Vector3 targetPoint =
                            targetingComp_ ? targetingComp_->CalculateAimPoint(noLockThrowDistance_)
                                           : (debrisPos + Irufemi::Vector3{0.0f, 0.0f, noLockThrowDistance_});
                        Irufemi::Vector3 throwDir =
                            Irufemi::Math::Normalize(Irufemi::Math::Subtract(targetPoint, debrisPos));
                        comp->SetThrowDirection(throwDir);
                    }
                }
            }
        }
    }
}

Irufemi::Vector2 GravityPlayerComponent::CalculatePlayerScreenUV() const {
    // ポストプロセス（重力歪み等）の中心基準となる自機右手のスクリーンUV座標を算出する
    auto engine = GetEngine();
    if (!engine || !gameObject_) {
        return kFallbackScreenUV;
    }

    auto* cameraManager = engine->GetCameraManager();
    auto* camera = cameraManager ? cameraManager->GetActiveCamera() : nullptr;
    if (!camera) {
        return kFallbackScreenUV;
    }

    // 右手ボーンソケットが取得できれば右手座標、未取得時は自機ワールド座標を歪み中心にする
    Irufemi::Vector3 worldPos{0.0f, 0.0f, 0.0f};
    bool hasPos = false;
    if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
        if (auto handPos = skinned->GetBoneWorldPosition("mixamorig:RightHand")) {
            worldPos = *handPos;
            hasPos = true;
        }
    }
    if (!hasPos) {
        if (auto transform = GetTransform()) {
            worldPos = transform->GetWorldPosition();
            hasPos = true;
        }
    }
    if (!hasPos) {
        return kFallbackScreenUV;
    }

    const Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    const float w = worldPos.x * viewProj.m[0][3] + worldPos.y * viewProj.m[1][3] + worldPos.z * viewProj.m[2][3] +
                    viewProj.m[3][3];
    if (w <= kMinProjectionW) {
        return kFallbackScreenUV;
    }

    const Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);
    const float u = std::clamp((clipPos.x + 1.0f) * 0.5f, kScreenUVMin, kScreenUVMax);
    const float v = std::clamp((1.0f - clipPos.y) * 0.5f, kScreenUVMin, kScreenUVMax);
    return {u, v};
}

void GravityPlayerComponent::PlayRightHandGravityPulse() const {
    // 右手ボーン位置から重力パルスVFXを再生する。
    // 常駐アタッチ済みリグを優先再利用することでプレイ中の動的生成スパイクを避け、未配置シーンのみ動的生成へフォールバック。
    if (!gameObject_) {
        return;
    }

    // 1. まずPlayer配下（PlayerVFXRoot ->
    // GravityCastPulseRoot）に事前アタッチされた常駐VFXリグを探索（ゼロアロケーション再生）
    std::shared_ptr<Irufemi::GameObject> attachedPulseRoot = nullptr;
    std::function<void(const Irufemi::GameObject&)> findPulseRoot = [&](const Irufemi::GameObject& node) {
        for (const auto& child : node.GetChildren()) {
            if (!child || child->IsDestroyed()) {
                continue;
            }
            if (child->GetName() == "GravityCastPulseRoot" ||
                child->GetSourcePrefabPath().find("player_gravity_cast_pulse") != std::string::npos) {
                attachedPulseRoot = child;
                return;
            }
            findPulseRoot(*child);
            if (attachedPulseRoot) {
                return;
            }
        }
    };
    findPulseRoot(*gameObject_);

    auto* skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>();
    std::optional<Irufemi::Vector3> handWorldPos =
        skinned ? skinned->GetBoneWorldPosition("mixamorig:RightHand") : std::nullopt;

    if (attachedPulseRoot) {
        if (handWorldPos) {
            if (auto* pulseTransform = attachedPulseRoot->GetTransform()) {
                Irufemi::Vector3 localPos = *handWorldPos;
                if (auto parentObj = attachedPulseRoot->GetParent()) {
                    if (auto* parentTransform = parentObj->GetTransform()) {
                        Irufemi::Matrix4x4 invParentWorld = Irufemi::Math::Inverse(parentTransform->GetWorldMatrix());
                        localPos = Irufemi::Math::Transform(*handWorldPos, invParentWorld);
                    }
                }
                pulseTransform->SetPosition(localPos);
                pulseTransform->CheckAndComputeMatrix();
            }
        }
        attachedPulseRoot->SetIsActive(true);
        for (auto* pe : attachedPulseRoot->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>()) {
            if (pe) {
                pe->Restart(false);
            }
        }
        return;
    }

    // 2. 事前アタッチが無いシーン用フォールバック：EffectManager経由で動的生成し、寿命コンポーネントを補完
    auto* fxMgr = EffectManagerComponent::GetInstance();
    if (!fxMgr) {
        return;
    }

    Irufemi::Vector3 localOffset{0.0f, 0.0f, 0.0f};
    if (handWorldPos) {
        if (auto* transform = GetTransform()) {
            Irufemi::Matrix4x4 invParentWorld = Irufemi::Math::Inverse(transform->GetWorldMatrix());
            localOffset = Irufemi::Math::Transform(*handWorldPos, invParentWorld);
        }
    }
    auto spawned = fxMgr->PlayAttachedEffect("GravityCastPulse", gameObject_->shared_from_this(), localOffset);

    if (spawned) {
        if (!spawned->GetComponent<Irufemi::LifetimeComponent>()) {
            auto lifetime = spawned->AddComponent<Irufemi::LifetimeComponent>();
            if (lifetime) {
                lifetime->SetLifeTime(kFallbackPulseLifetime);
            }
        }
        for (auto* pe : spawned->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>()) {
            if (pe) {
                pe->Restart(false);
            }
        }
    }
}

void GravityPlayerComponent::TriggerThrowRecoilShake() {
    auto camObj = mainCameraObj_.lock();
    if (!camObj && gameObject_) {
        if (auto scene = gameObject_->GetScene()) {
            camObj = scene->FindGameObject("MainCamera");
            mainCameraObj_ = camObj;
        }
    }
    if (camObj) {
        if (auto shake = camObj->GetComponent<Irufemi::CameraShakeComponent>()) {
            shake->PlayShake(kRecoilShakeIntensity, kRecoilShakeFrames, kRecoilShakeFrequency);
        }
    }
}
