#pragma once

#ifdef EditorMode
#include "Core/IEditorPanel.h"
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <vector>
#include <atomic>

struct ImGuiTextFilter;

namespace Irufemi {
class DirectoryWatcher;
}

/**
 * @struct FileEntry
 * @brief キャッシュ用のファイルエントリ情報
 */
struct FileEntry {
    std::filesystem::path path;
    std::string filenameString; // 文字化け防止済みのUTF-8文字列
    std::string ext;            // 小文字化済みの拡張子
    bool isDirectory;
};

/**
 * @struct DirectoryNode
 * @brief キャッシュ用のディレクトリツリーノード
 */
struct DirectoryNode {
    std::filesystem::path path;
    std::string folderName;
    std::vector<FileEntry> files;                               // このフォルダ内のファイル一覧
    std::vector<std::unique_ptr<DirectoryNode>> subDirectories; // サブディレクトリ一覧
};

/**
 * @class ProjectBrowserPanel
 * @brief プロジェクト内のファイルやディレクトリを閲覧・操作するパネル
 */
class ProjectBrowserPanel : public IEditorPanel {
public:
    /// @brief コンストラクタ
    ProjectBrowserPanel();
    /// @brief デストラクタ
    ~ProjectBrowserPanel() override;

    /**
     * @brief パネルの初期化を行う
     * @param editorManager 親となる EditorManager のポインタ
     */
    void Initialize(EditorManager* editorManager) override;

    /// @brief プロジェクトブラウザの ImGui UI を描画する
    void Draw() override;

    /**
     * @brief パネル名を取得する
     * @return パネル名 ("Project")
     */
    const char* GetName() const override {
        return "Project";
    }

    /**
     * @brief ファイルシステムを同期スキャンし、キャッシュを最新状態に更新する
     */
    void RefreshCache();

    /**
     * @brief バックグラウンドスレッドでファイルシステムを非同期スキャンする
     */
    void RequestAsyncRefresh();

private:
    /// @brief 非同期スキャンの完了を確認し、キャッシュへ反映する
    void PollAsyncRefresh();

    /**
     * @brief ディレクトリツリーを再帰的に描画する
     * @param node 描画対象のディレクトリノード
     */
    void DrawProjectBrowserTree(const DirectoryNode* node);

    /**
     * @brief 指定パスに対応するディレクトリノードをツリーから検索する
     * @param node 探索開始ノード
     * @param targetPath 検索対象のパス
     * @return 見つかったノードのポインタ（見つからない場合は nullptr）
     */
    const DirectoryNode* FindNode(const DirectoryNode* node, const std::filesystem::path& targetPath) const;

    /**
     * @brief 指定ノード配下のファイル・サブディレクトリ情報を再帰的に構築する
     * @param node 構築対象のディレクトリノード
     */
    static void BuildDirectoryTree(DirectoryNode* node);

    /**
     * @brief スキャン対象から除外すべきディレクトリ名かどうかを判定する
     * @param folderName フォルダ名
     * @return 除外対象の場合 true
     */
    static bool ShouldIgnoreDirectory(const std::string& folderName);

    EditorManager* editorManager_ = nullptr;

    // Project Browser 用のパス管理
    std::filesystem::path projectRootPath_;
    std::filesystem::path currentProjectBrowserPath_;
    std::filesystem::path selectedPath_;

    // キャッシュ
    std::unique_ptr<DirectoryNode> rootNode_;

    // Project Browser 用の検索フィルタ
    std::unique_ptr<ImGuiTextFilter> projectBrowserFilter_;

    // Project Browser 用のファイル操作状態
    std::filesystem::path renamingTarget_;
    char projectBrowserInputBuffer_[256] = "";
    bool isCreatingFolder_ = false;

    // 自動ファイル監視
    std::unique_ptr<Irufemi::DirectoryWatcher> directoryWatcher_;
    std::atomic<bool> isCacheDirty_ = false;
    std::future<std::unique_ptr<DirectoryNode>> pendingRefreshFuture_;
};

#endif // EditorMode
