#pragma once

#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace Irufemi {

/**
 * @struct BootSplashConfig
 * @brief 起動時ネイティブOSスプラッシュ（PlatformSplash）の表示設定
 * @details DirectX12 初期化前の最速段階で表示される軽量スプラッシュの外観と動作を制御します。
 *          ゲーム固有のテーマカラーやロゴ画像をエンジン側にハードコードせず、外部から注入するための構造体です。
 */
struct BootSplashConfig {
    bool enabled = false;                              ///< スプラッシュを表示するか
    std::wstring title = L"IrufemiEngine";             ///< メインタイトル文字列
    std::wstring subtitle = L"Initializing Engine..."; ///< サブタイトル文字列
    std::string imagePath;                             ///< 任意背景画像パス（.png/.jpg/.bmp、空ならプロシージャル描画）
    int32_t width = 640;                               ///< スプラッシュウィンドウ横幅 (px)
    int32_t height = 360;                              ///< スプラッシュウィンドウ縦幅 (px)
    uint32_t backgroundColorRgb = 0x181A1F;            ///< 背景色 (0xRRGGBB、既定: ニュートラルダーク)
    uint32_t accentColorRgb = 0x4E8DF5;                ///< アクセント／プログレスバー色 (0xRRGGBB)
    uint32_t textColorRgb = 0xE6E8EC;                  ///< メインテキスト色 (0xRRGGBB)
    uint32_t subTextColorRgb = 0x949AA8;               ///< サブテキスト／進捗文字色 (0xRRGGBB)
    bool showProgressBar = true;                       ///< 下部プログレスバーおよび進捗ステータスを表示するか
};

/**
 * @class PlatformSplash
 * @brief 専用UIスレッド上で動作する軽量ネイティブ Win32 ブートスプラッシュ
 * @details DirectX12 やレンダリング基盤の初期化が完了する前に即座に画面へフィードバックを提示します。
 *          RAII 設計により、初期化途中で例外が発生した場合でもデストラクタで安全にウィンドウとスレッドを破棄します。
 */
class PlatformSplash final {
public:
    /// @brief コンストラクタ・デストラクタ
    PlatformSplash() = default;
    ~PlatformSplash();

    PlatformSplash(const PlatformSplash&) = delete;
    PlatformSplash& operator=(const PlatformSplash&) = delete;
    PlatformSplash(PlatformSplash&&) = delete;
    PlatformSplash& operator=(PlatformSplash&&) = delete;

    /**
     * @brief スプラッシュウィンドウを別スレッドで起動・表示する
     * @param[in] config 表示設定
     */
    void Show(const BootSplashConfig& config);

    /**
     * @brief スプラッシュに表示する進捗ステータスとプログレス率を更新する（スレッドセーフ）
     * @param[in] statusText 現在実行中の初期化フェーズを示す文字列
     * @param[in] progress 進捗率（0.0f〜1.0f）
     */
    void SetStatusText(const std::wstring& statusText, float progress);

    /**
     * @brief スプラッシュウィンドウを閉じ、ワーカースレッドの終了を待機する
     */
    void Hide();

    /**
     * @brief スプラッシュが表示中かどうかを取得する
     * @return 表示中なら true
     */
    bool IsActive() const {
        return isActive_.load(std::memory_order_acquire);
    }

private:
    /// @brief スプラッシュ専用UIスレッドのメインループ
    void ThreadMain();
    /// @brief 設定された背景画像パスからビットマップを読み込む
    void LoadBackgroundBitmap();
    /// @brief スプラッシュウィンドウの描画処理を行う
    /// @param[in] hwnd 描画対象ウィンドウハンドル
    void Paint(HWND hwnd);

    /// @brief スプラッシュウィンドウのメッセージプロシージャ
    static LRESULT CALLBACK SplashWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    /// @brief 0xRRGGBB 形式の色値を Win32 の COLORREF へ変換する
    /// @param[in] rgb 0xRRGGBB 形式の色値
    /// @return 変換後の COLORREF
    static COLORREF ToColorRef(uint32_t rgb);

private:
    BootSplashConfig config_{};
    std::thread workerThread_;
    std::atomic<bool> isActive_{false};
    std::atomic<bool> closeRequested_{false};
    std::atomic<HWND> hwnd_{nullptr};

    mutable std::mutex statusMutex_;
    std::wstring statusText_ = L"Starting...";
    float progress_ = 0.0f;

    HBITMAP backgroundBitmap_ = nullptr;
    int32_t bitmapWidth_ = 0;
    int32_t bitmapHeight_ = 0;
};

} // namespace Irufemi
