#pragma once
#include "Framework/Component/Component.h"
#include "PostProcessSettings.h"
#include <vector>
#include <memory>

namespace Irufemi {

/**
 * @class GlobalPostProcessComponent
 * @brief 動的な Post Process Volume (Volume Framework 互換)
 */
class GlobalPostProcessComponent : public Component {
public:
    GlobalPostProcessComponent() = default;
    ~GlobalPostProcessComponent() override = default;

    /// @brief 開始時にポストプロセス設定を適用する
    void Start() override;
    /// @brief 毎フレーム更新処理
    void Update() override;
    /// @brief 無効化時の処理
    void OnDisable() override;
    /// @brief 破棄時の処理
    void OnDestroy() override;
    /// @brief インスペクター編集用プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief エディットモード中に Update を実行するかどうかを返す
    /// @return 実行可能なら true
    bool CanUpdateInEditMode() const override {
        return true;
    }
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "GlobalPostProcessComponent";
    }
    /// @brief コンポーネントのクローンを作成する
    /// @return 複製されたコンポーネント
    std::shared_ptr<Component> Clone() override;

    // JSON Serialization
    /// @brief ポストプロセス設定を JSON へシリアライズする
    /// @return シリアライズされた JSON
    nlohmann::json Serialize() override;
    /// @brief JSON からポストプロセス設定をデシリアライズする
    /// @param[in] j 読み込む JSON データ
    void Deserialize(const nlohmann::json& j) override;

    // 内部設定リストへのアクセス（エディタ用）
    /// @brief オーバーライド設定リストを取得する
    /// @return 設定リストへの const 参照
    const std::vector<std::shared_ptr<IPostProcessSettings>>& GetOverrides() const {
        return overrides_;
    }
    /// @brief オーバーライド設定を末尾に追加する
    /// @param[in] setting 追加するポストプロセス設定
    void AddOverride(std::shared_ptr<IPostProcessSettings> setting) {
        if (!setting) {
            return;
        }
        overrides_.push_back(std::move(setting));
    }
    /**
     * @brief 指定インデックスに設定を挿入する（エディタのUndo/Redo用）
     */
    void InsertOverride(size_t index, std::shared_ptr<IPostProcessSettings> setting) {
        if (!setting) {
            return;
        }
        if (index <= overrides_.size()) {
            overrides_.insert(overrides_.begin() + index, std::move(setting));
        } else {
            overrides_.push_back(std::move(setting));
        }
    }
    /// @brief 指定インデックスのオーバーライド設定を削除する
    /// @param[in] index 削除対象のインデックス
    void RemoveOverride(size_t index) {
        if (index < overrides_.size()) {
            overrides_.erase(overrides_.begin() + index);
        }
    }

private:
    std::vector<std::shared_ptr<IPostProcessSettings>> overrides_;
};

} // namespace Irufemi
