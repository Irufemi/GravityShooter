#include "Framework/UI/DebugConsole.h"
#include <cstdint>
#include "Framework/Utility/ConsoleCommandSystem.h"
#include "Core/Utility/Log.h"

#ifdef USE_IMGUI
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#endif

namespace Irufemi {

DebugConsole::DebugConsole() {
    AddLog("=== Irufemi Developer Console ===");
    AddLog("Type 'help' to view all registered commands.");
}

void DebugConsole::AddLog(const std::string& message) {
    // ログ履歴へ追記し、上限超過時は古い行から破棄して自動スクロールを予約
    logHistory_.push_back(message);
    if (logHistory_.size() > kMaxLogCount) {
        logHistory_.pop_front();
    }
    scrollToBottom_ = true;
}

void DebugConsole::ClearLog() {
    logHistory_.clear();
}

void DebugConsole::RegisterQuickCommand(const std::string& label, const std::string& command) {
    // 同一ラベルが登録済みならコマンドを上書き、未登録なら末尾へ追加
    for (auto& entry : quickCommands_) {
        if (entry.label == label) {
            entry.command = command;
            return;
        }
    }
    quickCommands_.push_back({label, command});
}

void DebugConsole::ClearQuickCommands() {
    quickCommands_.clear();
}

void DebugConsole::Execute(const std::string& commandLine) {
    if (commandLine.empty()) {
        return;
    }

    // 実行コマンドをログと履歴へ記録し、組み込みコマンド（clear / help）を優先処理
    AddLog("> " + commandLine);

    commandHistory_.push_back(commandLine);
    historyPos_ = -1;

    if (commandLine == "clear" || commandLine == "cls") {
        ClearLog();
        return;
    }

    if (commandLine == "help") {
        AddLog("--- Available Commands ---");
        auto commands = ConsoleCommandSystem::GetAllCommands();
        for (const auto& cmd : commands) {
            AddLog("  " + cmd.name + " : " + cmd.description);
        }
        AddLog("--------------------------");
        return;
    }

    // 組み込み以外は ConsoleCommandSystem へ委譲し、失敗時はエラー出力
    bool success = ConsoleCommandSystem::ExecuteCommand(commandLine);
    if (!success) {
        AddLog("[Error] Failed to execute: '" + commandLine + "'");
    }
}

void DebugConsole::Draw([[maybe_unused]] bool isF1Triggered) {
#ifdef USE_IMGUI
    // F1 キーで開閉をトグルし、開いた直後は入力欄へフォーカスを戻す
    if (isF1Triggered) {
        isOpen_ = !isOpen_;
        if (isOpen_) {
            reclaimFocus_ = true;
        }
    }

    if (!isOpen_) {
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    float consoleWidth = io.DisplaySize.x * 0.7f;
    float consoleHeight = io.DisplaySize.y * 0.45f;

    ImGui::SetNextWindowSize(ImVec2(consoleWidth, consoleHeight), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - consoleWidth) * 0.5f, 20.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.88f);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin("Developer Console (F1 to Close)", &isOpen_, windowFlags)) {
        ImGui::End();
        return;
    }

    // クイックコマンドボタンバー（アプリケーション側から登録されたボタンを動的表示）
    for (const auto& entry : quickCommands_) {
        if (ImGui::Button(entry.label.c_str())) {
            Execute(entry.command);
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Help")) {
        Execute("help");
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Log")) {
        ClearLog();
    }

    ImGui::Separator();

    // ログスクロール領域
    const float footerHeight = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing();
    ImGui::BeginChild("ScrollingRegion", ImVec2(0, -footerHeight), false, ImGuiWindowFlags_HorizontalScrollbar);

    for (const auto& item : logHistory_) {
        ImVec4 color = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        if (item.rfind("> ", 0) == 0) {
            color = ImVec4(0.0f, 0.9f, 1.0f, 1.0f); // シアン (コマンド入力)
        } else if (item.rfind("[Error]", 0) == 0) {
            color = ImVec4(1.0f, 0.3f, 0.3f, 1.0f); // 赤 (エラー)
        } else if (item.rfind("[Command]", 0) == 0) {
            color = ImVec4(0.0f, 1.0f, 0.6f, 1.0f); // 緑 (実行ログ)
        }
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(item.c_str());
        ImGui::PopStyleColor();
    }

    if (scrollToBottom_) {
        ImGui::SetScrollHereY(1.0f);
        scrollToBottom_ = false;
    }
    ImGui::EndChild();

    ImGui::Separator();

    // 上下キーによるコマンド履歴の巡回コールバック
    ImGuiInputTextFlags inputFlags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory;
    auto historyCallback = [](ImGuiInputTextCallbackData* data) -> int32_t {
        auto* console = static_cast<DebugConsole*>(data->UserData);
        if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
            const int32_t prevHistoryPos = console->historyPos_;
            if (data->EventKey == ImGuiKey_UpArrow) {
                if (console->historyPos_ == -1) {
                    console->historyPos_ = static_cast<int32_t>(console->commandHistory_.size()) - 1;
                } else if (console->historyPos_ > 0) {
                    console->historyPos_--;
                }
            } else if (data->EventKey == ImGuiKey_DownArrow) {
                if (console->historyPos_ != -1) {
                    if (++console->historyPos_ >= static_cast<int32_t>(console->commandHistory_.size())) {
                        console->historyPos_ = -1;
                    }
                }
            }

            if (prevHistoryPos != console->historyPos_) {
                const char* historyStr =
                    (console->historyPos_ >= 0) ? console->commandHistory_[console->historyPos_].c_str() : "";
                data->DeleteChars(0, data->BufTextLen);
                data->InsertChars(0, historyStr);
            }
        }
        return 0;
    };

    // テキスト入力欄と Enter 確定・Execute ボタンによるコマンド発行
    ImGui::PushItemWidth(-100);
    if (ImGui::InputText("##ConsoleInput", inputBuffer_, IM_ARRAYSIZE(inputBuffer_), inputFlags, historyCallback,
                         this)) {
        std::string command(inputBuffer_);
        Execute(command);
        inputBuffer_[0] = '\0';
        reclaimFocus_ = true;
    }
    ImGui::PopItemWidth();

    ImGui::SetItemDefaultFocus();
    if (reclaimFocus_) {
        ImGui::SetKeyboardFocusHere(-1);
        reclaimFocus_ = false;
    }

    ImGui::SameLine();
    if (ImGui::Button("Execute", ImVec2(90, 0))) {
        std::string command(inputBuffer_);
        Execute(command);
        inputBuffer_[0] = '\0';
        reclaimFocus_ = true;
    }

    ImGui::End();
#endif // USE_IMGUI
}

} // namespace Irufemi
