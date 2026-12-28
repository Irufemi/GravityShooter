#pragma once

#include <cstdint>
#include <string>

namespace Irufemi {

class IrufemiEngine;
class BaseScene;

/**
 * @class IBenchmarkCase
 * @brief 本番コードから完全隔離されたベンチマーク1ケースを表す純粋仮想インターフェース
 * @details 旧実装（Baseline）と現行実装（Optimized）を同一条件・同一ハーネス上で
 *          公正にA/B比較するための Strategy インターフェースです。
 */
class IBenchmarkCase {
public:
    /// @brief 仮想デストラクタ
    virtual ~IBenchmarkCase() = default;

    /**
     * @brief ケース識別名を取得する（CSV・Markdown表の行見出しに使用）
     * @return ケース名
     */
    virtual std::string GetName() const = 0;

    /**
     * @brief 比較カテゴリ名を取得する（例: "ObjectScaling", "RenderGraph"）
     * @return カテゴリ名
     */
    virtual std::string GetCategory() const = 0;

    /**
     * @brief 当該ケースの対象オブジェクト数を取得する
     * @return オブジェクト数
     */
    virtual uint32_t GetObjectCount() const = 0;

    /**
     * @brief 計測開始前のリソース生成・固定シード配置を行う
     * @param[in] engine エンジン本体
     * @param[in] scene 所属する隔離ベンチマークシーン
     */
    virtual void Setup(IrufemiEngine* engine, BaseScene* scene) = 0;

    /**
     * @brief 毎フレームの更新処理を実行する
     * @param[in] deltaTime フレーム経過時間（秒）
     */
    virtual void Update(float deltaTime) = 0;

    /**
     * @brief 必要に応じた追加描画コマンドを発行する
     */
    virtual void Draw() {}

    /**
     * @brief 計測終了後のリソース破棄を行う（呼び出し前に BenchmarkRunner が WaitForGPU を完了済み）
     */
    virtual void Teardown() = 0;

    /**
     * @brief レポート備考欄へ記載する補足情報（任意）
     * @return 補足文字列
     */
    virtual std::string GetNotes() const {
        return "";
    }
};

} // namespace Irufemi
