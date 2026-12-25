#include "Player/PlayerTargetingComponent.h"
#include "Player/TargetableComponent.h"
#include "UI/LockonMarkerUIComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Physics/CollisionManager.h"
#include "Core/Math/MathFunction.h"
#include "Core/Shape/LinePrimitive.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Audio/SoundHelper.h"
#include <algorithm>
#include <limits>
#include <cmath>
#include <unordered_set>

namespace {

constexpr float kLockonRadius2DMin = 10.0f;
constexpr float kLockonRadius2DMax = 1000.0f;
constexpr float kWeightMin = 0.0f;
constexpr float kWeightMax = 100.0f;

constexpr uint32_t kAllCollisionLayersMask = 0xFFFFFFFFu;
constexpr float kOcclusionDistanceMargin = 1.0f;
constexpr float kVisibilityRaycastPadding = 10.0f;
constexpr float kVisibilityCheckInterval = 0.1f;
constexpr uint32_t kMaxAsyncRaycastsPerFrame = 4; // 1フレームあたりの非同期レイキャスト発行上限（負荷平準化）

constexpr float kLockonSeBasePitch = 1.0f;
constexpr float kLockonSeMaxPitchSteps = 5.0f;
constexpr float kLockonSePitchStep = 0.08f;
constexpr float kLockonSeVolume = 0.75f;
constexpr float kCancelSeVolume = 0.55f;
constexpr float kCancelSePitch = 1.15f;

const Irufemi::Vector4 kLockonHighlightColor = {1.0f, 1.0f, 0.0f, 1.0f};

} // namespace

PlayerTargetingComponent::~PlayerTargetingComponent() {
    CleanupAsyncTasksAndHighlights();
}

void PlayerTargetingComponent::OnDestroy() {
    CleanupAsyncTasksAndHighlights();
}

void PlayerTargetingComponent::CleanupAsyncTasksAndHighlights() {
    // 破棄時に未完了の非同期レイキャストが残っている場合、シーン/CollisionManager 破棄との競合を防ぐため完了待機する
    for (auto& [id, cache] : visibilityCache_) {
        if (cache.pendingTask && cache.pendingTask->valid()) {
            cache.pendingTask->wait();
        }
    }
    visibilityCache_.clear();
    RestoreAllOutlineHighlights();
}

void PlayerTargetingComponent::Initialize() {
    TryFindLockonMarkerUI();
}

void PlayerTargetingComponent::Start() {
    TryFindLockonMarkerUI();
}

void PlayerTargetingComponent::SetEnabled(bool enabled) {
    if (isEnabled_ == enabled) {
        return;
    }
    isEnabled_ = enabled;
    if (!isEnabled_) {
        ClearTargets();
        RestoreAllOutlineHighlights();
        hoverTarget_ = nullptr;
        if (auto markerUI = lockonMarkerUI_.lock()) {
            markerUI->SyncTargets({}, nullptr);
        }
    }
}

void PlayerTargetingComponent::TryFindLockonMarkerUI() {
    if (!lockonMarkerUI_.expired() || !gameObject_) {
        return;
    }
    if (auto scene = gameObject_->GetScene()) {
        // まずは O(1) 名前検索を試行
        if (auto namedObj = scene->FindGameObject("LockonMarkerUI")) {
            if (auto ui = namedObj->GetComponent<LockonMarkerUIComponent>()) {
                lockonMarkerUI_ = ui->weak_from_this();
                return;
            }
        }
        // 未検出時のみ全走査へフォールバック
        for (const auto& obj : scene->GetGameObjectsSnapshot()) {
            if (auto ui = obj->GetComponent<LockonMarkerUIComponent>()) {
                lockonMarkerUI_ = ui->weak_from_this();
                break;
            }
        }
    }
}

void PlayerTargetingComponent::Update() {
    if (!isEnabled_) {
        return;
    }

    // 自機が撃破状態（Dying）または入力無効の場合は自律的に即時停止する（フェイルセーフ）
    if (auto ship = gameObject_) {
        if (auto playerComp = ship->GetComponent<RailShooterPlayerComponent>()) {
            if (playerComp->GetCurrentFlightState() == PlayerFlightState::Dying || !playerComp->IsInputEnabled()) {
                if (hoverTarget_ || !queuedTargets_.empty()) {
                    ClearTargets();
                    RestoreAllOutlineHighlights();
                    hoverTarget_ = nullptr;
                    if (auto markerUI = lockonMarkerUI_.lock()) {
                        markerUI->SyncTargets({});
                    }
                }
                return;
            }
        }
    }

    // 死んだオブジェクトやターゲット不可になったオブジェクトをキューから削除する (C++20 std::erase_if)
    std::erase_if(queuedTargets_, [this](const std::shared_ptr<Irufemi::GameObject>& obj) {
        if (!obj || !obj->GetIsActive() || obj->IsDestroyed()) {
            return true;
        }

        // TargetableComponent による共通ターゲット可否判定
        if (auto targetable = obj->GetComponent<TargetableComponent>()) {
            return !targetable->IsTargetable() || !IsTargetTypeAllowed(targetable->GetTargetType());
        }

        return true;
    });

    UpdateHoverTarget();

    if (lockonMarkerUI_.expired()) {
        if (auto engine = GetEngine()) {
            float dt = engine->GetGameDeltaTime();
            uiSearchTimer_ += dt;
            if (uiSearchTimer_ >= kUISearchInterval) {
                uiSearchTimer_ = 0.0f;
                TryFindLockonMarkerUI();
            }
        }
    } else {
        uiSearchTimer_ = 0.0f;
    }

    if (auto markerUI = lockonMarkerUI_.lock()) {
        markerUI->SetMaxLockonCount(maxLockonCount_);
        confirmedTargetsBuffer_.assign(queuedTargets_.begin(), queuedTargets_.end());
        markerUI->SyncTargets(confirmedTargetsBuffer_, hoverTarget_);
    }

    // ロックオン・ホバー対象のアウトラインハイライトを同期更新 (Juice)
    UpdateOutlineHighlights();
}

void PlayerTargetingComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterPropertyRange("Lockon Radius 2D", &lockonRadius2D_, kLockonRadius2DMin, kLockonRadius2DMax);
    RegisterPropertyRange("Weight 2D", &weight2D_, kWeightMin, kWeightMax);
    RegisterPropertyRange("Weight 3D", &weight3D_, kWeightMin, kWeightMax);
    RegisterProperty("Max Lockon Count", &maxLockonCount_);
}

void PlayerTargetingComponent::UpdateHoverTarget() {
    // 2D/3Dハイブリッド照準選定 ＋ Amortization（負荷分散）による遮蔽判定:
    // 1. 保留中の非同期 Raycast 結果をポーリングして視線キャッシュを更新（weak_ptr で UAF を防止）
    // 2. score = 2D距離 * w2D + 3D距離 * w3D で「照準近傍かつ手前の敵」を最優先評価
    // 3. 初回検出のみ同期 Raycast で壁裏透過ロックを防ぎ、追尾継続中は 0.1秒間隔の非同期 Raycast へ切替
    hoverTarget_ = nullptr;

    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto cameraManager = engine->GetCameraManager();
    if (!cameraManager || !cameraManager->GetActiveCamera()) {
        return;
    }
    auto camera = cameraManager->GetActiveCamera();

    Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    float viewWidth = camera->GetViewportWidth();
    float viewHeight = camera->GetViewportHeight();

    auto inputManager = engine->GetInputManager();
    Irufemi::Vector2 screenCenter =
        inputManager ? inputManager->GetVirtualCursorPosition() : Irufemi::Vector2{viewWidth * 0.5f, viewHeight * 0.5f};
    float currentTime = engine->GetTotalTime();

    // 1. 保留中の非同期レイキャストをポーリングして視線キャッシュを更新
    for (auto it = visibilityCache_.begin(); it != visibilityCache_.end();) {
        auto targetObj = it->second.targetObject.lock();
        TargetVisibilityCache& cache = it->second;

        // オブジェクトが破棄されていたらキャッシュから安全に削除 (UAF防止)
        if (!targetObj || !targetObj->GetIsActive() || targetObj->IsDestroyed()) {
            it = visibilityCache_.erase(it);
            continue;
        }

        if (cache.pendingTask) {
            if (cache.pendingTask->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                auto result = cache.pendingTask->get();
                bool hit = result.first;
                Irufemi::RaycastHit hitInfo = result.second;

                bool canSee = true;
                auto transform = targetObj->GetComponent<Irufemi::TransformComponent>();
                if (transform) {
                    Irufemi::Vector3 targetPos = transform->GetWorldPosition();
                    Irufemi::Vector3 cameraPos = camera->GetTranslate();
                    float dist3D = Irufemi::Math::Length(Irufemi::Math::Subtract(targetPos, cameraPos));

                    if (hit && hitInfo.hitObject != nullptr) {
                        if (hitInfo.hitObject != targetObj.get() &&
                            hitInfo.distance < dist3D - kOcclusionDistanceMargin) {
                            canSee = false; // 障害物に遮蔽されている
                        }
                    }
                }
                cache.canSee = canSee;
                cache.hasCheckedOnce = true;
                cache.pendingTask.reset();
            }
        }
        ++it;
    }

    std::shared_ptr<Irufemi::GameObject> bestTarget = nullptr;
    float bestScore = (std::numeric_limits<float>::max)();

    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }
    auto playerObj = gameObject_;
    auto collisionManager = engine->GetCollisionManager();
    // 遮蔽判定は建造物（Environment）のみを対象とし、自機周囲の保持ガレキ等による誤遮蔽を防止
    uint32_t envMask = collisionManager ? collisionManager->GetLayerMask("Environment") : kAllCollisionLayersMask;

    // 2. ターゲット候補のスコアリングと評価（再利用バッファにより毎フレームの動的確保をゼロ化）
    TargetableComponent::CopyTargetsTo(targetSnapshotBuffer_);
    uint32_t dispatchedAsyncRaycasts = 0;
    for (auto targetComp : targetSnapshotBuffer_) {
        if (!targetComp || !targetComp->IsTargetable() || !IsTargetTypeAllowed(targetComp->GetTargetType())) {
            continue;
        }

        auto obj = targetComp->GetGameObject();
        if (!obj || !obj->GetIsActive() || obj->IsDestroyed()) {
            continue;
        }

        auto transform = obj->GetComponent<Irufemi::TransformComponent>();
        if (transform) {

            Irufemi::Vector3 worldPos = transform->GetWorldPosition();
            Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);

            if (clipPos.z >= 0.0f && clipPos.z <= 1.0f) {
                float screenX = (clipPos.x + 1.0f) * 0.5f * viewWidth;
                float screenY = (1.0f - clipPos.y) * 0.5f * viewHeight;

                float dx = screenX - screenCenter.x;
                float dy = screenY - screenCenter.y;
                float dist2DSq = dx * dx + dy * dy;

                if (dist2DSq <= lockonRadius2D_ * lockonRadius2D_) {
                    Irufemi::Vector3 cameraPos = camera->GetTranslate();
                    Irufemi::Vector3 toTarget = Irufemi::Math::Subtract(worldPos, cameraPos);
                    float dist3D = Irufemi::Math::Length(toTarget);

                    // 2D距離だけでは遠方敵を誤吸着し、3D距離だけでは画面端の敵を不自然に吸着するため、
                    // 両者を重み付け加算したハイブリッドスコアで照準近傍かつ手前の敵を最優先する。
                    float score = std::sqrt(dist2DSq) * weight2D_ + dist3D * weight3D_;

                    if (score < bestScore) {
                        auto& cache = visibilityCache_[obj->GetInstanceID()];
                        cache.targetObject = obj->shared_from_this();

                        if (!cache.hasCheckedOnce) {
                            // 初回は同期Raycastで遮蔽を即座に確定し、壁裏敵の一瞬の透過ロックオンを防止
                            Irufemi::Vector3 dir = Irufemi::Math::Normalize(toTarget);
                            Irufemi::Ray ray;
                            ray.origin = cameraPos;
                            ray.diff = dir;
                            Irufemi::RaycastHit hitInfo{};
                            bool hit = collisionManager
                                           ? collisionManager->Raycast(ray, hitInfo, dist3D + kVisibilityRaycastPadding,
                                                                       envMask, playerObj)
                                           : false;

                            bool canSee = true;
                            if (hit && hitInfo.hitObject != nullptr) {
                                if (hitInfo.hitObject != obj && hitInfo.distance < dist3D - kOcclusionDistanceMargin) {
                                    canSee = false;
                                }
                            }
                            cache.canSee = canSee;
                            cache.hasCheckedOnce = true;
                            cache.lastCheckTime = currentTime;
                        } else {
                            // 2回目以降:
                            // 一定時間以上経過していれば、フレーム上限内で非同期レイキャストを発行（Amortization +
                            // Throttling）
                            if (dispatchedAsyncRaycasts < kMaxAsyncRaycastsPerFrame &&
                                currentTime - cache.lastCheckTime > kVisibilityCheckInterval && !cache.pendingTask &&
                                collisionManager) {
                                ++dispatchedAsyncRaycasts;
                                cache.lastCheckTime = currentTime;
                                Irufemi::Vector3 dir = Irufemi::Math::Normalize(toTarget);
                                Irufemi::Ray ray;
                                ray.origin = cameraPos;
                                ray.diff = dir;

                                cache.pendingTask = std::make_unique<std::future<std::pair<bool, Irufemi::RaycastHit>>>(
                                    collisionManager->RaycastAsync(engine->GetThreadPool(), ray,
                                                                   dist3D + kVisibilityRaycastPadding, envMask,
                                                                   playerObj));
                            }
                        }

                        // 視認可能な場合のみベストターゲット候補とする
                        if (cache.canSee) {
                            bestScore = score;
                            bestTarget = obj->shared_from_this();
                        }
                    }
                }
            }
        }
    }

    hoverTarget_ = bestTarget;
}

void PlayerTargetingComponent::MarkTarget(size_t maxLockOn) {
    // 現在ホバー中の最良ターゲットをロックオンキューへ確定登録（上限は所持ガレキ数と連動）
    if (queuedTargets_.size() >= maxLockOn) {
        return;
    }

    if (hoverTarget_) {
        queuedTargets_.push_back(hoverTarget_);
        // 【Juice】ロックオン数に応じた音階上昇SE（Rez風マルチロック感）
        float pitch =
            kLockonSeBasePitch +
            (std::min)(static_cast<float>(queuedTargets_.size() - 1), kLockonSeMaxPitchSteps) * kLockonSePitchStep;
        SoundHelper::Play(GameSE::HudSnap, kLockonSeVolume, pitch);
        if (onTargetMarkedCallback_) {
            onTargetMarkedCallback_(queuedTargets_.size());
        }
    }
}

void PlayerTargetingComponent::ClearTargets(bool playCancelSE) {
    bool hadTargets = !queuedTargets_.empty();
    RestoreAllOutlineHighlights();
    queuedTargets_.clear();
    if (playCancelSE && hadTargets) {
        SoundHelper::Play(GameSE::MenuCancel, kCancelSeVolume, kCancelSePitch);
    }
}

void PlayerTargetingComponent::AddExplicitTarget(const std::shared_ptr<Irufemi::GameObject>& target) {
    if (!target) {
        return;
    }
    // 既に同一ターゲットがキューに存在しないかチェック
    for (const auto& q : queuedTargets_) {
        if (q == target) {
            return;
        }
    }
    queuedTargets_.push_back(target);
    UpdateOutlineHighlights();
}

std::shared_ptr<Irufemi::GameObject> PlayerTargetingComponent::PopTarget() {
    if (queuedTargets_.empty()) {
        return nullptr;
    }
    auto target = std::move(queuedTargets_.front());
    queuedTargets_.pop_front();
    UpdateOutlineHighlights();
    return target;
}

Irufemi::Vector3 PlayerTargetingComponent::CalculateAimPoint(float maxDistance) const {
    // ノーロック投擲時の目標ワールド座標を算出:
    // 仮想カーソル位置から3Dレイを飛ばし、敵・敵シールド・建造物に当たればその着弾点、無衝突なら最大距離先を返す。
    auto engine = GetEngine();
    if (!engine) {
        return {0.0f, 0.0f, 0.0f};
    }

    auto cameraManager = engine->GetCameraManager();
    auto inputManager = engine->GetInputManager();
    if (!cameraManager || !cameraManager->GetActiveCamera() || !inputManager) {
        return {0.0f, 0.0f, 0.0f};
    }

    auto camera = cameraManager->GetActiveCamera();
    float width = camera->GetViewportWidth();
    float height = camera->GetViewportHeight();
    Irufemi::Vector2 cursorPos = inputManager->GetVirtualCursorPosition();

    Irufemi::Matrix4x4 viewProjInv = Irufemi::Math::Inverse(camera->GetViewProjectionMatrix3D());
    Irufemi::Ray ray = Irufemi::Math::ScreenPointToRay(cursorPos, width, height, viewProjInv);

    Irufemi::RaycastHit hitInfo;
    if (auto collisionManager = engine->GetCollisionManager()) {
        // 自機や周回ガレキへの誤爆を防ぎ、敵・敵シールド・環境建造物のみを照準レイ対象とする
        uint32_t aimMask = collisionManager->GetLayerMask("Enemy") | collisionManager->GetLayerMask("Debris_Enemy") |
                           collisionManager->GetLayerMask("Environment");
        if (collisionManager->Raycast(ray, hitInfo, maxDistance, aimMask, gameObject_)) {
            return hitInfo.hitPoint;
        }
    }

    return Irufemi::Math::Add(ray.origin, Irufemi::Math::Multiply(maxDistance, ray.diff));
}

void PlayerTargetingComponent::UpdateOutlineHighlights() {
    // 確定ロックオン中のターゲットだけアウトラインを黄色に差し替え、解除時は退避しておいた元の色へ復元する
    currentTargetIdsBuffer_.clear();

    // 照準ホバー（カーソル近傍）では3Dモデルのアウトライン色は変えず、
    // プレイヤーが右クリックで明示的に確定したロックオンターゲット（queuedTargets_）のみをハイライトする
    for (const auto& target : queuedTargets_) {
        if (target && target->GetIsActive() && !target->IsDestroyed()) {
            currentTargetIdsBuffer_.push_back(target->GetInstanceID());
        }
    }

    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;

    // 1. 今回ロック解除されたオブジェクトを元の色に戻す
    for (auto it = originalOutlineColors_.begin(); it != originalOutlineColors_.end();) {
        uint64_t id = it->first;
        if (std::find(currentTargetIdsBuffer_.begin(), currentTargetIdsBuffer_.end(), id) ==
            currentTargetIdsBuffer_.end()) {
            if (scene) {
                if (auto obj = scene->FindGameObjectByID(id)) {
                    if (auto maskComp = obj->GetComponent<Irufemi::EffectMaskComponent>()) {
                        auto params = maskComp->GetCustomParams();
                        params.color1 = it->second;
                        maskComp->SetCustomParams(params);
                    }
                }
            }
            it = originalOutlineColors_.erase(it);
        } else {
            ++it;
        }
    }

    // 2. 確定ロックオン中のターゲットを警告レモンイエローにハイライト
    auto applyHighlight = [&](const std::shared_ptr<Irufemi::GameObject>& obj) {
        if (!obj || !obj->GetIsActive() || obj->IsDestroyed()) {
            return;
        }
        if (auto maskComp = obj->GetComponent<Irufemi::EffectMaskComponent>()) {
            uint64_t id = obj->GetInstanceID();
            if (originalOutlineColors_.find(id) == originalOutlineColors_.end()) {
                originalOutlineColors_[id] = maskComp->GetCustomParams().color1;
            }
            auto params = maskComp->GetCustomParams();
            params.color1 = kLockonHighlightColor;
            maskComp->SetCustomParams(params);
        }
    };

    for (const auto& target : queuedTargets_) {
        applyHighlight(target);
    }
}

void PlayerTargetingComponent::RestoreAllOutlineHighlights() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (scene) {
        for (const auto& [id, color] : originalOutlineColors_) {
            if (auto obj = scene->FindGameObjectByID(id)) {
                if (auto maskComp = obj->GetComponent<Irufemi::EffectMaskComponent>()) {
                    auto params = maskComp->GetCustomParams();
                    params.color1 = color;
                    maskComp->SetCustomParams(params);
                }
            }
        }
    }
    originalOutlineColors_.clear();
}
