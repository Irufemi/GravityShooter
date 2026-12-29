#include <string>
#include <cstdint>
#include <memory>
#include <vector>
#include <algorithm>

#include "Platform/WindowsAPI/WinApp.h"
#include "Platform/Input/InputManager.h"
#include "Platform/Input/Mouse.h"
#include "Framework/UI/DebugUI.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/StringUtility.h"

#include <Windows.h>
#include <timeapi.h>
#include <dwmapi.h>
#include <DbgHelp.h>
#include <strsafe.h>
#include <shellapi.h>

#define ENABLE_ESCAPE_EXIT 0 // 1: 有効, 0: 無効

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "Dbghelp.lib")
#pragma comment(lib, "dwmapi.lib")

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

namespace Irufemi {

WinApp::~WinApp() {
    Finalize();
}

bool WinApp::Initialize(HINSTANCE hInstance, int32_t width, int32_t height, const std::wstring& title,
                        bool showImmediately) {

    hInstance_ = hInstance;
    clientWidth_ = width;
    clientHeight_ = height;
    windowTitle_ = title;
    isShown_ = false;

    // システムタイマーの分解能を上げる
    if (!timerPeriodSet_) {
        timerPeriodSet_ = (timeBeginPeriod(1) == TIMERR_NOERROR);
    }

    // 起動時ホワイトフラッシュ防止用のダーク背景ブラシを生成
    if (!backgroundBrush_) {
        backgroundBrush_ = CreateSolidBrush(RGB(12, 13, 18));
    }

    // WNDCLASS 登録およびウィンドウ生成
    WNDCLASSW wc{};
    // ウィンドウプロシージャ
    wc.lpfnWndProc = &WinApp::WndProc;
    // ウィンドウクラス名
    wc.lpszClassName = className_.c_str();
    // インスタンスハンドル
    wc.hInstance = hInstance;
    // カーソル
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    // 背景ブラシ（OSデフォルト白背景の露出を防止）
    wc.hbrBackground = backgroundBrush_;

    // ウィンドウクラスを登録する
    ATOM atom = RegisterClassW(&wc);
    didRegisterClass_ = (atom != 0); // 既に登録済みなら 0(解除しない)

    // ウィンドウサイズの算出
    RECT wrc = {0, 0, clientWidth_, clientHeight_};

    // クライアント領域をもとに実際のサイズにwrcを変更してもらう
    AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, false);

    // ウィンドウの生成（WS_VISIBLE は付与せず、Show() で明示的に表示する）
    hwnd_ = CreateWindowW(wc.lpszClassName,     // 利用するクラス名
                          windowTitle_.c_str(), // タイトルバーの文字列
                          WS_OVERLAPPEDWINDOW,  // 標準的なオーバーラップウィンドウスタイル
                          CW_USEDEFAULT,        // 表示X座標(OS既定)
                          CW_USEDEFAULT,        // 表示Y座標(OS既定)
                          wrc.right - wrc.left, // ウィンドウ横幅
                          wrc.bottom - wrc.top, // ウィンドウ縦幅
                          nullptr,              // 親ウィンドウハンドル
                          nullptr,              // メニューハンドル
                          wc.hInstance,         // インスタンスハンドル
                          this                  // オプション
    );
    if (!hwnd_) {
        return false;
    }

    // ShowWindow 前に DWM ダークタイトルバーを適用し、タイトルバーの白フラッシュを防止
    BOOL useDarkMode = TRUE;
    DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof(useDarkMode));

    SetWindowTextW(hwnd_, windowTitle_.c_str());

    if (showImmediately) {
        Show();
    }

    // 実クライアントサイズ
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    clientWidth_ = cr.right - cr.left;
    clientHeight_ = cr.bottom - cr.top;

    // Raw Inputデバイス（マウス）の登録
    RAWINPUTDEVICE rid[1];
    rid[0].usUsagePage = 0x01; // HID_USAGE_PAGE_GENERIC
    rid[0].usUsage = 0x02;     // HID_USAGE_GENERIC_MOUSE
    rid[0].dwFlags = 0;        // ウィンドウがアクティブな時のみ受け取る
    rid[0].hwndTarget = hwnd_;
    RegisterRawInputDevices(rid, 1, sizeof(rid[0]));

    // ドラッグ＆ドロップを受け付ける
    DragAcceptFiles(hwnd_, TRUE);

    return true;
}

void WinApp::Show() {
    if (!hwnd_ || isShown_) {
        return;
    }
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    SetForegroundWindow(hwnd_);
    isShown_ = true;
}

void WinApp::Finalize() {
    SetWindowsKeyLock(false);
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (didRegisterClass_ && !className_.empty() && hInstance_) { // 自分が登録した場合のみ解除
        UnregisterClassW(className_.c_str(), hInstance_);
        didRegisterClass_ = false;
    }
    if (backgroundBrush_) {
        DeleteObject(backgroundBrush_);
        backgroundBrush_ = nullptr;
    }
    if (timerPeriodSet_) {
        timeEndPeriod(1);
        timerPeriodSet_ = false;
    }
    isShown_ = false;
}

void WinApp::SetCursorLocked(bool lock) {
    cursorLocked_ = lock;
    if (inputManager_) {
        if (auto* mouse = inputManager_->GetMouse()) {
            // ゲーム画面が最前面の時だけロック状態を反映する
            if (GetForegroundWindow() == hwnd_) {
                mouse->SetLocked(cursorLocked_);
            }
        }
    }
}

void WinApp::SetInputManager(InputManager* inputManager) {
    inputManager_ = inputManager;
    // InputManagerがセットされた時点で、現在のロック状態を適用する
    if (inputManager_) {
        if (auto* mouse = inputManager_->GetMouse()) {
            // ウィンドウが既にアクティブならロックを適用
            if (GetFocus() == hwnd_) {
                mouse->SetLocked(cursorLocked_);
            }
        }
    }
}

bool WinApp::ProcessMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            return false;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return true;
}

LRESULT CALLBACK WinApp::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* pThis = reinterpret_cast<WinApp*>(cs->lpCreateParams);
        if (pThis) {
            pThis->hwnd_ = hWnd; // ここで先に設定
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        }
        return TRUE; // NCCREATE 成功
    }

    // thisポインタを取得
    auto* pThis = reinterpret_cast<WinApp*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

#ifdef USE_IMGUI
    // カーソルがロックされていない場合のみImGuiにメッセージを渡す
    if (pThis && !pThis->IsCursorLocked()) {
        if (DebugUI::WndProcHandler(hWnd, msg, wParam, lParam)) {
            // ImGuiがメッセージを処理した場合、以降の処理は行わない
            return TRUE;
        }
    }
#endif // USE_IMGUI

    if (msg == WM_SETCURSOR) {
        if (pThis && pThis->IsCursorLocked()) {
            SetCursor(nullptr);
            return TRUE;
        }
    }

    if (pThis) {
        return pThis->HandleMessage(hWnd, msg, wParam, lParam);
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

LRESULT WinApp::HandleMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_INPUT: {
        UINT dwSize = 0;
        GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &dwSize, sizeof(RAWINPUTHEADER));
        if (dwSize > 0) {
            alignas(RAWINPUT) BYTE stackBuf[128];
            std::vector<BYTE> heapBuf;
            BYTE* bufPtr = stackBuf;
            if (dwSize > sizeof(stackBuf)) {
                heapBuf.resize(dwSize);
                bufPtr = heapBuf.data();
            }
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, bufPtr, &dwSize,
                                sizeof(RAWINPUTHEADER)) == dwSize) {
                RAWINPUT* raw = reinterpret_cast<RAWINPUT*>(bufPtr);
                if (raw->header.dwType == RIM_TYPEMOUSE) {
                    if (inputManager_) {
                        if (auto* mouse = inputManager_->GetMouse()) {
                            // 通常の相対移動のみ（絶対座標移動等は除外）
                            if ((raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0) {
                                float dx = static_cast<float>(raw->data.mouse.lLastX);
                                float dy = static_cast<float>(raw->data.mouse.lLastY);
                                mouse->AddRawDelta(dx, dy);
                            }
                        }
                    }
                }
            }
        }
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    case WM_KEYDOWN:
#if ENABLE_ESCAPE_EXIT
        if (wParam == VK_ESCAPE) {
            PostMessage(hWnd, WM_CLOSE, 0, 0);
        }
#endif
        return 0;
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
        // Altキー押下時のWindowsデフォルト動作（警告音など）を無効化
        return 0;
    case WM_SYSCOMMAND:
        // Altキー押下によるメニューバーへのフォーカス（画面フリーズの原因）を無効化
        if ((wParam & 0xfff0) == SC_KEYMENU) {
            return 0;
        }
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    case WM_MOUSEWHEEL:
        if (inputManager_) {
            if (auto* mouse = inputManager_->GetMouse()) {
                float wheelDelta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
                mouse->SetWheelDelta(wheelDelta);
            }
        }
        return 0;
    case WM_SETFOCUS: // ウィンドウがアクティブになった
        activeHwnd_ = hwnd_;
        if (inputManager_) {
            if (auto* mouse = inputManager_->GetMouse()) {
                mouse->SetLocked(cursorLocked_);
            }
        }
        return 0;

    case WM_KILLFOCUS: // ウィンドウが非アクティブになった
        if (activeHwnd_ == hwnd_) {
            activeHwnd_ = nullptr;
        }
        if (inputManager_) {
            if (auto* mouse = inputManager_->GetMouse()) {
                mouse->SetLocked(false);
            }
        }
        return 0;
    case WM_ENTERSIZEMOVE:
        isResizing_ = true;
        hasPendingResize_ = false;
        return 0;
    case WM_EXITSIZEMOVE:
        isResizing_ = false;
        if (hasPendingResize_ && engine_ && pendingWidth_ > 0 && pendingHeight_ > 0 &&
            (pendingWidth_ != clientWidth_ || pendingHeight_ != clientHeight_)) {
            clientWidth_ = pendingWidth_;
            clientHeight_ = pendingHeight_;
            engine_->OnResize(pendingWidth_, pendingHeight_);
        }
        hasPendingResize_ = false;
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED && engine_) {
            int32_t width = LOWORD(lParam);
            int32_t height = HIWORD(lParam);
            if (width > 0 && height > 0) {
                if (isResizing_) {
                    // ドラッグ中の連続スワップチェーン再生成を抑止し、WM_EXITSIZEMOVE で一括適用する
                    pendingWidth_ = width;
                    pendingHeight_ = height;
                    hasPendingResize_ = true;
                } else if (width != clientWidth_ || height != clientHeight_) {
                    clientWidth_ = width;
                    clientHeight_ = height;
                    engine_->OnResize(width, height);
                }
            }
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;
    case WM_DROPFILES: {
        HDROP hDrop = reinterpret_cast<HDROP>(wParam);
        UINT fileCount = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
        if (fileCount > 0) {
            // 最初のファイルの必要文字数を取得して UTF-8 へ安全変換（日本語パス切り捨て防止）
            UINT requiredChars = DragQueryFileW(hDrop, 0, nullptr, 0);
            if (requiredChars > 0) {
                std::wstring filePathW(requiredChars + 1, L'\0');
                UINT copied = DragQueryFileW(hDrop, 0, filePathW.data(), requiredChars + 1);
                filePathW.resize(copied);
                droppedFilePath_ = ConvertString(filePathW);
            }
        }
        DragFinish(hDrop);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
}

LONG WINAPI WinApp::ExportDump(EXCEPTION_POINTERS* exception) {

    // 時刻を取得して、時刻を名前に入れたファイルを作成。Dumpディレクトリ以下に出力
    SYSTEMTIME time;
    GetLocalTime(&time);
    wchar_t filePath[MAX_PATH] = {0};
    std::wstring dumpDir = ConvertString(FileSystem::GetDumpPath());
    CreateDirectoryW(dumpDir.c_str(), nullptr);
    StringCchPrintfW(filePath, MAX_PATH, L"%ls/%04d-%02d%02d-%02d%02d.dmp", dumpDir.c_str(), time.wYear, time.wMonth,
                     time.wDay, time.wHour, time.wMinute);
    HANDLE dumpFileHandle =
        CreateFileW(filePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (dumpFileHandle != INVALID_HANDLE_VALUE) {
        // processId(このexeのId)とクラッシュ(例外)の発生したthreadIdを取得
        DWORD processId = GetCurrentProcessId();
        DWORD threadId = GetCurrentThreadId();
        // 設定情報を入力
        MINIDUMP_EXCEPTION_INFORMATION minidumpInformation{0};
        minidumpInformation.ThreadId = threadId;
        minidumpInformation.ExceptionPointers = exception;
        minidumpInformation.ClientPointers = TRUE;
        // Dumpを出力。MiniDumpNormalは最低限の情報を出力するフラグ
        MiniDumpWriteDump(GetCurrentProcess(), processId, dumpFileHandle, MiniDumpNormal, &minidumpInformation, nullptr,
                          nullptr);
        CloseHandle(dumpFileHandle);
    }
    // ほかに関連づけられているSEH例外ハンドラがあれば実行。通常はプロセスを終了する
    return EXCEPTION_EXECUTE_HANDLER;
}

void WinApp::SetDisplayMode(DisplayMode mode) {
    if (!hwnd_ || displayMode_ == mode) {
        return;
    }

    if (mode == DisplayMode::Borderless) {
        // Save current windowed rect
        GetWindowRect(hwnd_, &windowedRect_);

        // Change style to WS_POPUP (未表示状態なら WS_VISIBLE は Show() まで遅延)
        LONG style = WS_POPUP;
        if (isShown_) {
            style |= WS_VISIBLE;
        }
        SetWindowLongW(hwnd_, GWL_STYLE, style);

        // Get monitor info
        HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(monitor, &mi);

        // Resize and position window to fill the monitor
        SetWindowPos(hwnd_, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER);
    } else if (mode == DisplayMode::Windowed) {
        // Change style back to WS_OVERLAPPEDWINDOW (未表示状態なら WS_VISIBLE は Show() まで遅延)
        LONG style = WS_OVERLAPPEDWINDOW;
        if (isShown_) {
            style |= WS_VISIBLE;
        }
        SetWindowLongW(hwnd_, GWL_STYLE, style);

        // 規定のゲーム解像度（16:9）をクライアント領域として正確に復元
        int32_t targetClientW = 1280;
        int32_t targetClientH = 720;
        if (engine_) {
            targetClientW = engine_->GetGameResolutionWidth();
            targetClientH = engine_->GetGameResolutionHeight();
        }

        RECT wrc = {0, 0, targetClientW, targetClientH};
        AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, false);
        int32_t winW = wrc.right - wrc.left;
        int32_t winH = wrc.bottom - wrc.top;

        // 保存された位置があればその位置を基準に、なければ画面中央に配置
        int32_t winX = (windowedRect_.right - windowedRect_.left > 0) ? windowedRect_.left : 100;
        int32_t winY = (windowedRect_.right - windowedRect_.left > 0) ? windowedRect_.top : 100;

        // モニター作業領域（タスクバー除く）を考慮して画面内に収める
        HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(monitor, &mi);
        if (winX + winW > mi.rcWork.right || winX < mi.rcWork.left) {
            winX = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - winW) / 2;
        }
        if (winY + winH > mi.rcWork.bottom || winY < mi.rcWork.top) {
            winY = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - winH) / 2;
        }

        UINT swpFlags = SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER;
        if (isShown_) {
            swpFlags |= SWP_SHOWWINDOW;
        }
        SetWindowPos(hwnd_, HWND_NOTOPMOST, winX, winY, winW, winH, swpFlags);
    }

    displayMode_ = mode;
}

void WinApp::SetWindowsKeyLock(bool enable) {
    windowsKeyLockEnabled_ = enable;
    globalKeyLockEnabled_ = enable;
    activeHwnd_ = hwnd_;

    if (enable) {
        if (!keyboardHook_) {
            keyboardHook_ =
                SetWindowsHookExW(WH_KEYBOARD_LL, &WinApp::LowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
        }
    } else {
        if (keyboardHook_) {
            UnhookWindowsHookEx(keyboardHook_);
            keyboardHook_ = nullptr;
        }
    }
}

LRESULT CALLBACK WinApp::LowLevelKeyboardProc(int32_t nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode >= HC_ACTION && globalKeyLockEnabled_) {
        auto* pKbd = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
        if (pKbd) {
            // Alt + F4 は絶対にブロックせずOSへ通す（強制終了・脱出の保証）
            bool isAltDown = (pKbd->flags & LLKHF_ALTDOWN) != 0;
            if (isAltDown && pKbd->vkCode == VK_F4) {
                return CallNextHookEx(keyboardHook_, nCode, wParam, lParam);
            }

            // 自ウィンドウがアクティブな時のみWindowsキー/アプリキーを破棄
            if (GetForegroundWindow() == activeHwnd_) {
                if (pKbd->vkCode == VK_LWIN || pKbd->vkCode == VK_RWIN || pKbd->vkCode == VK_APPS) {
                    // 1 を返してOSへのキーイベント伝播を破棄
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(keyboardHook_, nCode, wParam, lParam);
}

} // namespace Irufemi