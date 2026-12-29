#pragma once
#include <cstdint>

#ifdef EditorMode
#include <memory>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include "imgui/imgui.h"
#include "Framework/Component/Component.h"
#include "Framework/GameObject/GameObject.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Framework/Component/Collider/AABBColliderComponent.h"
#include "Framework/Component/Collider/OBBColliderComponent.h"

namespace Irufemi::Editor::UI {

/**
 * @brief 指定 GameObject が保持するコンポーネントの shared_ptr を取得する
 * @param go 対象の GameObject
 * @param comp 検索対象のコンポーネント生ポインタ
 * @return 該当する shared_ptr（見つからない場合は nullptr）
 */
std::shared_ptr<Component> GetSharedComponent(GameObject* go, Component* comp);

/**
 * @brief コライダーコンポーネントの種類を Undo/Redo 対応で切り替える
 * @param go 対象の GameObject
 * @param oldComp 置換前のコライダーコンポーネント
 * @param newType 切り替え先のコライダー種別
 * @param actionManager Undo/Redo 用のアクションマネージャ
 */
void SwitchColliderType(GameObject* go, ColliderComponent* oldComp, ColliderComponent::ColliderType newType,
                        EditorActionManager* actionManager);

/**
 * @brief 直前の ImGui ドラッグ/スライダー編集を監視し、編集完了時に Undo コマンドを登録する
 * @tparam T 編集対象の値型
 * @param actionManager Undo/Redo 用のアクションマネージャ
 * @param valuePtr 編集対象の値へのポインタ
 */
template <typename T> void CheckUndoRedoDrag(EditorActionManager* actionManager, T* valuePtr) {
    if (!actionManager || !valuePtr) {
        return;
    }
    static std::unordered_map<ImGuiID, T> activeSessions;
    const ImGuiID itemId = ImGui::GetItemID();

    if (ImGui::IsItemActivated()) {
        activeSessions[itemId] = *valuePtr;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        auto it = activeSessions.find(itemId);
        if (it != activeSessions.end()) {
            T startValue = it->second;
            T endValue = *valuePtr;
            activeSessions.erase(it);
            actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<T>>(
                startValue, endValue, [valuePtr](CommandParamType<T> v) { *valuePtr = v; }));
        }
    } else if (ImGui::IsItemDeactivated()) {
        activeSessions.erase(itemId);
    }
}

/**
 * @brief コールバック付きで ImGui ドラッグ編集を監視し、編集完了時に Undo コマンドを登録する
 * @tparam T 編集対象の値型
 * @tparam Func 値適用セッターまたは変更後コールバック型
 * @param actionManager Undo/Redo 用のアクションマネージャ
 * @param valuePtr 編集対象の値へのポインタ
 * @param callback 値の適用または変更通知に用いるコールバック関数
 */
template <typename T, typename Func>
void CheckUndoRedoDrag(EditorActionManager* actionManager, T* valuePtr, Func&& callback) {
    if (!actionManager || !valuePtr) {
        return;
    }
    static std::unordered_map<ImGuiID, T> activeSessions;
    const ImGuiID itemId = ImGui::GetItemID();

    if (ImGui::IsItemActivated()) {
        activeSessions[itemId] = *valuePtr;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        auto it = activeSessions.find(itemId);
        if (it != activeSessions.end()) {
            T startValue = it->second;
            T endValue = *valuePtr;
            activeSessions.erase(it);
            if constexpr (std::is_invocable_v<Func, CommandParamType<T>>) {
                actionManager->PushAndExecute(
                    std::make_unique<ChangeValueCommand<T>>(startValue, endValue, std::forward<Func>(callback)));
            } else if constexpr (std::is_invocable_v<Func>) {
                actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<T>>(
                    startValue, endValue,
                    [valuePtr, cb = std::function<void()>(std::forward<Func>(callback))](CommandParamType<T> v) {
                        *valuePtr = v;
                        if (cb) {
                            cb();
                        }
                    }));
            }
        }
    } else if (ImGui::IsItemDeactivated()) {
        activeSessions.erase(itemId);
    }
}

/**
 * @brief チェックボックスやコンボボックス等の即時変更に対して Undo コマンドを登録・実行する
 * @tparam T 変更対象の値型
 * @param actionManager Undo/Redo 用のアクションマネージャ
 * @param oldVal 変更前の値
 * @param newVal 変更後の値
 * @param valuePtr 値を書き戻す対象ポインタ
 * @param onChanged 値変更後に呼び出す追加コールバック（省略可）
 */
template <typename T>
void PushInstantUndo(EditorActionManager* actionManager, const T& oldVal, const T& newVal, T* valuePtr,
                     std::function<void()> onChanged = nullptr) {
    if (!actionManager) {
        if (valuePtr) {
            *valuePtr = newVal;
        }
        if (onChanged) {
            onChanged();
        }
        return;
    }
    actionManager->PushAndExecute(
        std::make_unique<ChangeValueCommand<T>>(oldVal, newVal, [valuePtr, onChanged](CommandParamType<T> v) {
            if (valuePtr) {
                *valuePtr = v;
            }
            if (onChanged) {
                onChanged();
            }
        }));
}

/**
 * @brief セッター関数を用いて即時変更に対する Undo コマンドを登録・実行する
 * @tparam T 変更対象の値型
 * @tparam Func 値適用セッター関数型
 * @param actionManager Undo/Redo 用のアクションマネージャ
 * @param oldVal 変更前の値
 * @param newVal 変更後の値
 * @param setter 値を適用するセッター関数
 */
template <typename T, typename Func, std::enable_if_t<std::is_invocable_v<Func, CommandParamType<T>>, int32_t> = 0>
void PushInstantUndo(EditorActionManager* actionManager, const T& oldVal, const T& newVal, Func&& setter) {
    if (!actionManager) {
        setter(newVal);
        return;
    }
    actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<T>>(oldVal, newVal, std::forward<Func>(setter)));
}

/**
 * @brief 3カラム（名前、値、リセット）プロパティテーブルの描画を開始する
 * @param tableId テーブルの固有ID（デフォルトは "PropertiesTable"）
 * @return テーブルの構築に成功した場合は true
 */
bool BeginPropertyTable(const char* tableId = "PropertiesTable");

/**
 * @brief プロパティテーブルの描画を終了する
 */
void EndPropertyTable();

/**
 * @brief テーブルの第1カラムにプロパティのラベル（名前）を描画する
 * @param label 表示するプロパティ名
 * @param tooltip ホバー時に表示する説明文（省略可）
 */
void DrawPropertyLabel(const char* label, const char* tooltip = nullptr);

/**
 * @brief テーブルの第3カラムにリセットボタン（↺）を描画する
 * @param id ImGui用の固有ID（"##"から始めること）
 * @param isModified 値がデフォルトから変更されているか（trueならボタンが出現）
 * @param resetAction リセットボタンが押された際に実行される処理
 */
void DrawPropertyResetButton(const char* id, bool isModified, std::function<void()> resetAction);

/**
 * @brief コリジョンのレイヤーおよびマスク設定 UI を描画する
 * @param comp 対象コンポーネント
 * @param actionManager Undo/Redo 用のアクションマネージャ
 * @param[in,out] layer コリジョンレイヤーのビットフラグ
 * @param[in,out] mask 衝突対象マスクのビットフラグ
 */
void DrawCollisionLayerGUI(Component* comp, EditorActionManager* actionManager, uint32_t& layer, uint32_t& mask);

/**
 * @brief コライダー共通プロパティ（種別切替・オフセット・サイズ/半径・トリガー・レイヤー）の UI を描画する
 * @tparam T コライダーコンポーネントの具象型
 * @param comp 対象のコライダーコンポーネント
 * @param actionManager Undo/Redo 用のアクションマネージャ
 */
template <typename T> void DrawColliderCommonProperties(T* comp, EditorActionManager* actionManager) {
    if (!comp) {
        return;
    }
    std::weak_ptr<T> weakComp = std::dynamic_pointer_cast<T>(GetSharedComponent(comp->GetGameObject(), comp));

    if (BeginPropertyTable("ColliderProperties")) {
        // Collider Type Switcher
        ColliderComponent::ColliderType currentType = comp->GetColliderType();
        int32_t currentIdx = 0;
        if (currentType == ColliderComponent::ColliderType::AABB) {
            currentIdx = 0;
        } else if (currentType == ColliderComponent::ColliderType::Sphere) {
            currentIdx = 1;
        } else if (currentType == ColliderComponent::ColliderType::OBB) {
            currentIdx = 2;
        }

        const char* typeNames[] = {"Box (AABB)", "Sphere", "Box (OBB)"};
        ImGui::TableNextRow();
        DrawPropertyLabel("Collider Type");
        ImGui::TableSetColumnIndex(1);
        ImGui::PushItemWidth(-1);
        int32_t selectedIdx = currentIdx;
        if (ImGui::Combo("##ColliderType", &selectedIdx, typeNames, IM_ARRAYSIZE(typeNames))) {
            if (selectedIdx != currentIdx) {
                ColliderComponent::ColliderType newType = ColliderComponent::ColliderType::Sphere;
                if (selectedIdx == 0) {
                    newType = ColliderComponent::ColliderType::AABB;
                } else if (selectedIdx == 1) {
                    newType = ColliderComponent::ColliderType::Sphere;
                } else if (selectedIdx == 2) {
                    newType = ColliderComponent::ColliderType::OBB;
                }
                SwitchColliderType(comp->GetGameObject(), comp, newType, actionManager);
                ImGui::PopItemWidth();
                EndPropertyTable();
                return; // 置換後はコンポーネントが無効になるため即座にリターン
            }
        }
        ImGui::PopItemWidth();

        auto setOffset = [weakComp](const Irufemi::Vector3& v) {
            if (auto c = weakComp.lock()) {
                c->SetLocalOffset(v);
            }
        };

        Irufemi::Vector3 offset = comp->GetLocalOffset();
        ImGui::TableNextRow();
        DrawPropertyLabel("Offset");
        ImGui::TableSetColumnIndex(1);
        ImGui::PushItemWidth(-1);
        if (ImGui::DragFloat3("##Offset", &offset.x, 0.1f)) {
            comp->SetLocalOffset(offset);
        }
        ImGui::PopItemWidth();
        CheckUndoRedoDrag(actionManager, &offset, std::function<void(const Irufemi::Vector3&)>(setOffset));
        DrawPropertyResetButton("##OffsetReset", offset.x != 0.0f || offset.y != 0.0f || offset.z != 0.0f, [&]() {
            Irufemi::Vector3 oldO = comp->GetLocalOffset();
            PushInstantUndo(actionManager, oldO, Irufemi::Vector3{0, 0, 0},
                            std::function<void(const Irufemi::Vector3&)>(setOffset));
        });

        if constexpr (std::is_same_v<T, SphereColliderComponent>) {
            auto setRadius = [weakComp](float v) {
                if (auto c = weakComp.lock()) {
                    c->SetLocalRadius(v);
                }
            };

            float radius = comp->GetLocalRadius();
            ImGui::TableNextRow();
            DrawPropertyLabel("Radius");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##Radius", &radius, 0.1f, 0.0f, 1000.0f)) {
                comp->SetLocalRadius(radius);
            }
            ImGui::PopItemWidth();
            CheckUndoRedoDrag(actionManager, &radius, setRadius);
            DrawPropertyResetButton("##RadiusReset", radius != 1.0f, [&]() {
                float oldR = comp->GetLocalRadius();
                PushInstantUndo(actionManager, oldR, 1.0f, setRadius);
            });
        } else {
            auto setSize = [weakComp](const Irufemi::Vector3& v) {
                if (auto c = weakComp.lock()) {
                    c->SetLocalSize(v);
                }
            };

            Irufemi::Vector3 size = comp->GetLocalSize();
            ImGui::TableNextRow();
            DrawPropertyLabel("Size (Extents)");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat3("##Size", &size.x, 0.1f, 0.0f, 1000.0f)) {
                comp->SetLocalSize(size);
            }
            ImGui::PopItemWidth();
            CheckUndoRedoDrag(actionManager, &size, std::function<void(const Irufemi::Vector3&)>(setSize));
            DrawPropertyResetButton("##SizeReset", size.x != 1.0f || size.y != 1.0f || size.z != 1.0f, [&]() {
                Irufemi::Vector3 oldS = comp->GetLocalSize();
                PushInstantUndo(actionManager, oldS, Irufemi::Vector3{1, 1, 1},
                                std::function<void(const Irufemi::Vector3&)>(setSize));
            });
        }

        auto setTrigger = [weakComp](bool v) {
            if (auto c = weakComp.lock()) {
                c->SetTrigger(v);
            }
        };

        bool isTrigger = comp->IsTrigger();
        ImGui::TableNextRow();
        DrawPropertyLabel("Is Trigger");
        ImGui::TableSetColumnIndex(1);
        if (ImGui::Checkbox("##Is Trigger", &isTrigger)) {
            PushInstantUndo(actionManager, comp->IsTrigger(), isTrigger, setTrigger);
        }
        DrawPropertyResetButton("##TriggerReset", isTrigger, [&]() {
            bool oldT = comp->IsTrigger();
            PushInstantUndo(actionManager, oldT, false, setTrigger);
        });

        EndPropertyTable();
    }

    uint32_t layer = comp->GetLayer();
    uint32_t mask = comp->GetMask();
    DrawCollisionLayerGUI(comp, actionManager, layer, mask);
    comp->SetLayer(layer);
    comp->SetMask(mask);
}

/**
 * @brief カスタムエディタ未登録コンポーネント向けの汎用リフレクションプロパティ UI を描画する
 * @param component 描画対象のコンポーネント
 * @param actionManager Undo/Redo 用のアクションマネージャ
 */
void DrawFallbackPropertiesGUI(Component* component, EditorActionManager* actionManager);

/**
 * @brief 文字列が有効なプレハブアセットパス（ファイル存在かつ.json/.prefab）か判定する
 * @param path 判定対象パス（例: "resources/prefabs/Enemy_GravityGolem.json"）
 * @return プレハブとして編集可能な実在ファイルであれば true
 */
bool IsValidPrefabPath(const std::string& path);

/**
 * @brief 指定プレハブを編集する [Open Prefab] ボタンを描画し、クリック時に安全にPrefabModeへ遷移する
 * @param prefabPath プレハブファイルのパス
 * @param label ボタン表示名（nullptrなら ICON_FA_WRENCH " Open"）
 * @param buttonSize ボタンサイズ（0, 0 なら自動レイアウト）
 * @return ボタンが押されてPrefabModeに入った場合 true
 */
bool DrawOpenPrefabButton(const std::string& prefabPath, const char* label = nullptr, ImVec2 buttonSize = ImVec2(0, 0));

/**
 * @brief インスペクター最上部に配置する標準Prefabインスタンスヘッダーを描画する
 * @param prefabPath 参照元のプレハブパス (GameObject::GetSourcePrefabPath())
 * @param prefabRoot PrefabルートGameObject（指定時は「Apply」ボタンを表示し、その場の変更を元Prefabへ即上書き保存可能）
 * @return PrefabModeへ遷移した場合 true
 */
bool DrawPrefabHeaderBanner(const std::string& prefabPath, std::shared_ptr<GameObject> prefabRoot = nullptr);

/**
 * @brief コンポーネントヘッダー用の標準右クリックコンテキストメニュー（Remove Component等）を描画する
 * @param comp 対象コンポーネント
 * @param actionManager Undo/Redoアクションマネージャー
 * @return コンポーネントが削除された場合 true（呼び出し元は直ちに描画を終了すべき）
 */
bool DrawComponentContextMenu(Component* comp, EditorActionManager* actionManager);

/**
 * @brief ImGui ドラッグ＆ドロップターゲットを受け付け、拡張子検証とプレフィックス除去を行ったアセットパスを返す
 * @param[in] allowedExtensions 許可する小文字拡張子一覧（例: {".png", ".jpg"}）
 * @param[in] stripPrefixes 先頭から除去する相対プレフィックス一覧（例: {"resources/texture/", "resources/"}）
 * @return 条件に合致するアセットがドロップされた場合は正規化済みパス文字列、それ以外は std::nullopt
 */
std::optional<std::string> AcceptDroppedAssetPath(std::initializer_list<const char*> allowedExtensions,
                                                  std::initializer_list<const char*> stripPrefixes = {});

/**
 * @brief 浮動小数点値を指定ステップ単位に丸め、-0.0f を 0.0f に正規化する
 * @param value 丸め対象の値
 * @param step スナップ幅（0 以下の場合は丸めを行わず -0.0f のみ正規化）
 * @return スナップ後の値
 */
float SnapFloat(float value, float step);

/**
 * @brief 編集確定時に指定ステップへ自動スナップする ImGui::DragFloat ラッパー
 * @details 連続ドラッグ操作による float 加算誤差の蓄積を防ぎ、編集確定時（IsItemDeactivatedAfterEdit）に値を丸める。
 * @param label ImGui ラベル
 * @param[in,out] value 編集対象の float ポインタ
 * @param speed ドラッグ感度
 * @param minVal 最小値
 * @param maxVal 最大値
 * @param snapStep 編集確定時のスナップ幅（0 以下で無効）
 * @param format 表示フォーマット
 * @param flags ImGuiSliderFlags
 * @return 値が変更された（ドラッグ中または確定時のスナップ適用）場合は true
 */
bool DragFloatSnapped(const char* label, float* value, float speed = 0.1f, float minVal = 0.0f, float maxVal = 0.0f,
                      float snapStep = 0.01f, const char* format = "%.3f", ImGuiSliderFlags flags = 0);

/**
 * @brief 編集確定時に指定ステップへ自動スナップする ImGui::DragFloat3 ラッパー
 * @param label ImGui ラベル
 * @param[in,out] values 編集対象の float[3] 配列
 * @param speed ドラッグ感度
 * @param minVal 最小値
 * @param maxVal 最大値
 * @param snapStep 編集確定時のスナップ幅（0 以下で無効）
 * @param format 表示フォーマット
 * @param flags ImGuiSliderFlags
 * @return 値が変更された場合は true
 */
bool DragFloat3Snapped(const char* label, float values[3], float speed = 0.1f, float minVal = 0.0f, float maxVal = 0.0f,
                       float snapStep = 0.01f, const char* format = "%.3f", ImGuiSliderFlags flags = 0);

} // namespace Irufemi::Editor::UI

// 後方互換性エイリアス（既存の ComponentUIHelpers:: 呼び出しを 100% 維持）
namespace ComponentUIHelpers = Irufemi::Editor::UI;

#endif // EditorMode
