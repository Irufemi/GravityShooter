#include "Platform/WindowsAPI/PlatformSplash.h"

#include "Core/Utility/FileSystem.h"
#include "Core/Utility/StringUtility.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace Irufemi {

namespace {

constexpr const wchar_t* kSplashClassName = L"IrufemiPlatformSplashClass";
constexpr UINT kMsgUpdateStatus = WM_APP + 1;
constexpr int32_t kAccentBarHeight = 3;
constexpr int32_t kFooterHeight = 56;
constexpr int32_t kHorizontalPadding = 28;
constexpr int32_t kProgressBarHeight = 4;

} // namespace

PlatformSplash::~PlatformSplash() {
    Hide();
}

COLORREF PlatformSplash::ToColorRef(uint32_t rgb) {
    const BYTE r = static_cast<BYTE>((rgb >> 16) & 0xFF);
    const BYTE g = static_cast<BYTE>((rgb >> 8) & 0xFF);
    const BYTE b = static_cast<BYTE>(rgb & 0xFF);
    return RGB(r, g, b);
}

void PlatformSplash::Show(const BootSplashConfig& config) {
    if (!config.enabled || isActive_.load(std::memory_order_acquire)) {
        return;
    }

    // 初期表示テキストを共有状態へ設定し、メインスレッドをブロックしない専用UIスレッドを起動
    config_ = config;
    closeRequested_.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(statusMutex_);
        statusText_ = config_.subtitle.empty() ? L"Initializing..." : config_.subtitle;
        progress_ = 0.0f;
    }

    if (workerThread_.joinable()) {
        workerThread_.join();
    }
    isActive_.store(true, std::memory_order_release);
    workerThread_ = std::thread(&PlatformSplash::ThreadMain, this);
}

void PlatformSplash::SetStatusText(const std::wstring& statusText, float progress) {
    if (!isActive_.load(std::memory_order_acquire)) {
        return;
    }

    // 表示テキストと進捗率を排他更新し、スプラッシュウィンドウへ非同期で再描画を通知
    {
        std::lock_guard<std::mutex> lock(statusMutex_);
        statusText_ = statusText;
        progress_ = std::clamp(progress, 0.0f, 1.0f);
    }

    HWND hwnd = hwnd_.load(std::memory_order_acquire);
    if (hwnd) {
        PostMessageW(hwnd, kMsgUpdateStatus, 0, 0);
    }
}

void PlatformSplash::Hide() {
    // 終了フラグを立てて WM_CLOSE を送信し、UIスレッドの完全終了を待機
    closeRequested_.store(true, std::memory_order_release);

    HWND hwnd = hwnd_.load(std::memory_order_acquire);
    if (hwnd) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }

    if (workerThread_.joinable()) {
        workerThread_.join();
    }

    hwnd_.store(nullptr, std::memory_order_release);
    isActive_.store(false, std::memory_order_release);
}

void PlatformSplash::LoadBackgroundBitmap() {
    if (config_.imagePath.empty()) {
        return;
    }

    // WIC で背景画像をデコードし、GDI で描画可能な 32bpp BGRA 形式へ変換
    std::string resolvedPath = FileSystem::GetResourcePath(config_.imagePath);
    std::wstring widePath = ConvertString(resolvedPath);

    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) {
        return;
    }

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromFilename(widePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                            &decoder);
    if (FAILED(hr) || !decoder) {
        // フォールバック: 指定パスをそのまま試行
        widePath = ConvertString(config_.imagePath);
        hr = factory->CreateDecoderFromFilename(widePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                                &decoder);
        if (FAILED(hr) || !decoder) {
            return;
        }
    }

    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr) || !frame) {
        return;
    }

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr) || !converter) {
        return;
    }

    hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                               WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) {
        return;
    }

    UINT imgW = 0;
    UINT imgH = 0;
    hr = converter->GetSize(&imgW, &imgH);
    if (FAILED(hr) || imgW == 0 || imgH == 0) {
        return;
    }

    // トップダウン DIB セクションを確保し、WIC からピクセルデータをコピーして HBITMAP 化
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = static_cast<LONG>(imgW);
    bmi.bmiHeader.biHeight = -static_cast<LONG>(imgH); // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hbm = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hbm || !bits) {
        return;
    }

    const UINT stride = imgW * 4;
    const UINT bufferSize = stride * imgH;
    hr = converter->CopyPixels(nullptr, stride, bufferSize, static_cast<BYTE*>(bits));
    if (FAILED(hr)) {
        DeleteObject(hbm);
        return;
    }

    backgroundBitmap_ = hbm;
    bitmapWidth_ = static_cast<int32_t>(imgW);
    bitmapHeight_ = static_cast<int32_t>(imgH);
}

void PlatformSplash::ThreadMain() {
    // 専用スレッド上で COM（STA）を初期化し、WIC 画像ロードとウィンドウクラス登録を行う
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool comOwned = SUCCEEDED(comHr);

    LoadBackgroundBitmap();

    HINSTANCE hInstance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = &PlatformSplash::SplashWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kSplashClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_APPSTARTING);
    RegisterClassW(&wc);

    // プライマリモニター作業領域の中央に配置
    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    const int32_t winW = (std::max)(config_.width, 320);
    const int32_t winH = (std::max)(config_.height, 180);
    const int32_t posX = workArea.left + ((workArea.right - workArea.left) - winW) / 2;
    const int32_t posY = workArea.top + ((workArea.bottom - workArea.top) - winH) / 2;

    // タスクバーに表示されない最前面ポップアップウィンドウを作成してメッセージループを実行
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kSplashClassName, config_.title.c_str(), WS_POPUP,
                                posX, posY, winW, winH, nullptr, nullptr, hInstance, this);

    if (hwnd) {
        hwnd_.store(hwnd, std::memory_order_release);

        if (closeRequested_.load(std::memory_order_acquire)) {
            DestroyWindow(hwnd);
        } else {
            ShowWindow(hwnd, SW_SHOW);
            UpdateWindow(hwnd);

            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    // ウィンドウ破棄後に GDI リソース・ウィンドウクラス・COM を後始末
    hwnd_.store(nullptr, std::memory_order_release);

    if (backgroundBitmap_) {
        DeleteObject(backgroundBitmap_);
        backgroundBitmap_ = nullptr;
        bitmapWidth_ = 0;
        bitmapHeight_ = 0;
    }

    UnregisterClassW(kSplashClassName, hInstance);

    if (comOwned) {
        CoUninitialize();
    }

    isActive_.store(false, std::memory_order_release);
}

void PlatformSplash::Paint(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    if (!hdc) {
        return;
    }

    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int32_t w = rc.right - rc.left;
    const int32_t h = rc.bottom - rc.top;

    // ダブルバッファ用メモリDC
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldMemBmp = SelectObject(memDC, memBmp);

    const COLORREF bgColor = ToColorRef(config_.backgroundColorRgb);
    const COLORREF accentColor = ToColorRef(config_.accentColorRgb);
    const COLORREF textColor = ToColorRef(config_.textColorRgb);
    const COLORREF subTextColor = ToColorRef(config_.subTextColorRgb);

    // 1. 背景塗りつぶし
    HBRUSH bgBrush = CreateSolidBrush(bgColor);
    FillRect(memDC, &rc, bgBrush);
    DeleteObject(bgBrush);

    // 2. 任意背景画像がある場合は描画
    if (backgroundBitmap_ && bitmapWidth_ > 0 && bitmapHeight_ > 0) {
        HDC bmpDC = CreateCompatibleDC(memDC);
        HGDIOBJ oldBmp = SelectObject(bmpDC, backgroundBitmap_);
        SetStretchBltMode(memDC, HALFTONE);
        const int32_t drawH = config_.showProgressBar ? (h - kFooterHeight) : h;
        StretchBlt(memDC, 0, 0, w, drawH, bmpDC, 0, 0, bitmapWidth_, bitmapHeight_, SRCCOPY);
        SelectObject(bmpDC, oldBmp);
        DeleteDC(bmpDC);
    } else {
        // 画像未指定時: ニュートラルなプロシージャル外観（上部アクセントライン＋中央タイトル）
        RECT topBar{0, 0, w, kAccentBarHeight};
        HBRUSH accentBrush = CreateSolidBrush(accentColor);
        FillRect(memDC, &topBar, accentBrush);
        DeleteObject(accentBrush);

        SetBkMode(memDC, TRANSPARENT);

        HFONT titleFont =
            CreateFontW(-34, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HFONT subFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                    CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

        const int32_t contentH = config_.showProgressBar ? (h - kFooterHeight) : h;
        HGDIOBJ oldFont = SelectObject(memDC, titleFont);
        SetTextColor(memDC, textColor);
        RECT titleRect{kHorizontalPadding, contentH / 2 - 36, w - kHorizontalPadding, contentH / 2 + 10};
        DrawTextW(memDC, config_.title.c_str(), -1, &titleRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDC, subFont);
        SetTextColor(memDC, subTextColor);
        RECT subRect{kHorizontalPadding, contentH / 2 + 12, w - kHorizontalPadding, contentH / 2 + 38};
        DrawTextW(memDC, config_.subtitle.c_str(), -1, &subRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDC, oldFont);
        DeleteObject(titleFont);
        DeleteObject(subFont);
    }

    // 3. 下部ステータス＆プログレスバー
    if (config_.showProgressBar) {
        std::wstring statusCopy;
        float progressCopy = 0.0f;
        {
            std::lock_guard<std::mutex> lock(statusMutex_);
            statusCopy = statusText_;
            progressCopy = progress_;
        }

        RECT footerRect{0, h - kFooterHeight, w, h};
        HBRUSH footerBrush = CreateSolidBrush(RGB(16, 18, 22));
        FillRect(memDC, &footerRect, footerBrush);
        DeleteObject(footerBrush);

        // ステータス文字列
        SetBkMode(memDC, TRANSPARENT);
        HFONT statusFont =
            CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HGDIOBJ oldFont = SelectObject(memDC, statusFont);
        SetTextColor(memDC, subTextColor);

        RECT statusRect{kHorizontalPadding, h - kFooterHeight + 10, w - kHorizontalPadding, h - 22};
        DrawTextW(memDC, statusCopy.c_str(), -1, &statusRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        SelectObject(memDC, oldFont);
        DeleteObject(statusFont);

        // プログレスバー下地
        const int32_t barLeft = kHorizontalPadding;
        const int32_t barRight = w - kHorizontalPadding;
        const int32_t barTop = h - 16;
        const int32_t barBottom = barTop + kProgressBarHeight;
        RECT trackRect{barLeft, barTop, barRight, barBottom};
        HBRUSH trackBrush = CreateSolidBrush(RGB(42, 46, 56));
        FillRect(memDC, &trackRect, trackBrush);
        DeleteObject(trackBrush);

        // プログレスバー進捗
        const int32_t fillW = static_cast<int32_t>(static_cast<float>(barRight - barLeft) * progressCopy);
        if (fillW > 0) {
            RECT fillRect{barLeft, barTop, barLeft + fillW, barBottom};
            HBRUSH fillBrush = CreateSolidBrush(accentColor);
            FillRect(memDC, &fillRect, fillBrush);
            DeleteObject(fillBrush);
        }
    }

    // 4. 外周1pxの控えめな枠線
    HPEN borderPen = CreatePen(PS_SOLID, 1, RGB(52, 56, 66));
    HGDIOBJ oldPen = SelectObject(memDC, borderPen);
    HGDIOBJ oldBrush = SelectObject(memDC, GetStockObject(NULL_BRUSH));
    Rectangle(memDC, 0, 0, w, h);
    SelectObject(memDC, oldBrush);
    SelectObject(memDC, oldPen);
    DeleteObject(borderPen);

    // 転送
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldMemBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);

    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK PlatformSplash::SplashWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // ウィンドウ生成時に this ポインタを GWLP_USERDATA へ関連付け
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* pThis = reinterpret_cast<PlatformSplash*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        return TRUE;
    }

    auto* pThis = reinterpret_cast<PlatformSplash*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case kMsgUpdateStatus:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_PAINT:
        if (pThis) {
            pThis->Paint(hwnd);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace Irufemi
