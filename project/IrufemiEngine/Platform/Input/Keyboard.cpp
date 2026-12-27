#include "Platform/Input/Keyboard.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <array>

namespace Irufemi {

void Keyboard::Initialize() {
    currentKeys_.fill(0);
    previousKeys_.fill(0);
    consumedKeys_.fill(0);
}

void Keyboard::Update() {
    previousKeys_ = currentKeys_;
    if (!::GetKeyboardState(currentKeys_.data())) {
        // エラー処理: 失敗時は currentKeys_ をクリア
        currentKeys_.fill(0);
    }
    // 物理キーが離されたタイミングで消費状態を解除（押しっぱなし中の次フレーム再トリガーを防止）
    for (size_t i = 0; i < kKeyCount; ++i) {
        if (consumedKeys_[i] && (currentKeys_[i] & 0x80) == 0) {
            consumedKeys_[i] = 0;
        }
    }
}

void Keyboard::Clear() {
    currentKeys_.fill(0);
    previousKeys_.fill(0);
    consumedKeys_.fill(0);
}

void Keyboard::ConsumeKey(uint8_t key) {
    consumedKeys_[key] = 1;
}

bool Keyboard::IsKeyDown(uint8_t key) const {
    return !consumedKeys_[key] && (currentKeys_[key] & 0x80) != 0;
}
bool Keyboard::IsKeyUp(uint8_t key) const {
    return consumedKeys_[key] || (currentKeys_[key] & 0x80) == 0;
}
bool Keyboard::IsKeyPressed(uint8_t key) const {
    return !consumedKeys_[key] && !(previousKeys_[key] & 0x80) && (currentKeys_[key] & 0x80);
}
bool Keyboard::IsKeyReleased(uint8_t key) const {
    return !consumedKeys_[key] && (previousKeys_[key] & 0x80) && !(currentKeys_[key] & 0x80);
}

bool Keyboard::IsShiftDown() const {
    return IsKeyDown(VK_SHIFT) || IsKeyDown(VK_LSHIFT) || IsKeyDown(VK_RSHIFT);
}
bool Keyboard::IsCtrlDown() const {
    return IsKeyDown(VK_CONTROL) || IsKeyDown(VK_LCONTROL) || IsKeyDown(VK_RCONTROL);
}
bool Keyboard::IsAltDown() const {
    return IsKeyDown(VK_MENU) || IsKeyDown(VK_LMENU) || IsKeyDown(VK_RMENU);
}

// よく使うキーのO(1)直接配列ルックアップテーブル（ハッシュ探索・ヒープ確保ゼロ）
static uint8_t LookupVKFromDIK(uint8_t dik) {
    static constexpr std::array<uint8_t, 256> kLookupTable = []() constexpr {
        std::array<uint8_t, 256> table{};
        // 文字キー(WASDなどはVK_がそのまま)
        table[0x1E /*DIK_A*/] = 'A';
        table[0x30 /*DIK_B*/] = 'B';
        table[0x2E /*DIK_C*/] = 'C';
        table[0x20 /*DIK_D*/] = 'D';
        table[0x12 /*DIK_E*/] = 'E';
        table[0x21 /*DIK_F*/] = 'F';
        table[0x22 /*DIK_G*/] = 'G';
        table[0x23 /*DIK_H*/] = 'H';
        table[0x17 /*DIK_I*/] = 'I';
        table[0x24 /*DIK_J*/] = 'J';
        table[0x25 /*DIK_K*/] = 'K';
        table[0x26 /*DIK_L*/] = 'L';
        table[0x32 /*DIK_M*/] = 'M';
        table[0x31 /*DIK_N*/] = 'N';
        table[0x18 /*DIK_O*/] = 'O';
        table[0x19 /*DIK_P*/] = 'P';
        table[0x10 /*DIK_Q*/] = 'Q';
        table[0x13 /*DIK_R*/] = 'R';
        table[0x1F /*DIK_S*/] = 'S';
        table[0x14 /*DIK_T*/] = 'T';
        table[0x16 /*DIK_U*/] = 'U';
        table[0x2F /*DIK_V*/] = 'V';
        table[0x11 /*DIK_W*/] = 'W';
        table[0x2D /*DIK_X*/] = 'X';
        table[0x15 /*DIK_Y*/] = 'Y';
        table[0x2C /*DIK_Z*/] = 'Z';
        // 数字行
        table[0x0B /*DIK_0*/] = '0';
        table[0x02 /*DIK_1*/] = '1';
        table[0x03 /*DIK_2*/] = '2';
        table[0x04 /*DIK_3*/] = '3';
        table[0x05 /*DIK_4*/] = '4';
        table[0x06 /*DIK_5*/] = '5';
        table[0x07 /*DIK_6*/] = '6';
        table[0x08 /*DIK_7*/] = '7';
        table[0x09 /*DIK_8*/] = '8';
        table[0x0A /*DIK_9*/] = '9';
        // 修飾・制御
        table[0x01 /*DIK_ESCAPE*/] = VK_ESCAPE;
        table[0x0F /*DIK_TAB*/] = VK_TAB;
        table[0x39 /*DIK_SPACE*/] = VK_SPACE;
        table[0x1C /*DIK_RETURN*/] = VK_RETURN;
        table[0x0E /*DIK_BACK*/] = VK_BACK;
        table[0x2A /*DIK_LSHIFT*/] = VK_LSHIFT;
        table[0x36 /*DIK_RSHIFT*/] = VK_RSHIFT;
        table[0x1D /*DIK_LCONTROL*/] = VK_LCONTROL;
        table[0x9D /*DIK_RCONTROL*/] = VK_RCONTROL;
        table[0x38 /*DIK_LALT*/] = VK_LMENU;
        table[0xB8 /*DIK_RALT*/] = VK_RMENU;
        // 矢印キー
        table[0xC8 /*DIK_UP*/] = VK_UP;
        table[0xD0 /*DIK_DOWN*/] = VK_DOWN;
        table[0xCB /*DIK_LEFT*/] = VK_LEFT;
        table[0xCD /*DIK_RIGHT*/] = VK_RIGHT;
        // F1〜F12
        table[0x3B /*DIK_F1*/] = VK_F1;
        table[0x3C /*DIK_F2*/] = VK_F2;
        table[0x3D /*DIK_F3*/] = VK_F3;
        table[0x3E /*DIK_F4*/] = VK_F4;
        table[0x3F /*DIK_F5*/] = VK_F5;
        table[0x40 /*DIK_F6*/] = VK_F6;
        table[0x41 /*DIK_F7*/] = VK_F7;
        table[0x42 /*DIK_F8*/] = VK_F8;
        table[0x43 /*DIK_F9*/] = VK_F9;
        table[0x44 /*DIK_F10*/] = VK_F10;
        table[0x57 /*DIK_F11*/] = VK_F11;
        table[0x58 /*DIK_F12*/] = VK_F12;
        // --- テンキー(NUMPAD) ---
        table[0x52 /*DIK_NUMPAD0*/] = VK_NUMPAD0;
        table[0x4F /*DIK_NUMPAD1*/] = VK_NUMPAD1;
        table[0x50 /*DIK_NUMPAD2*/] = VK_NUMPAD2;
        table[0x51 /*DIK_NUMPAD3*/] = VK_NUMPAD3;
        table[0x4B /*DIK_NUMPAD4*/] = VK_NUMPAD4;
        table[0x4C /*DIK_NUMPAD5*/] = VK_NUMPAD5;
        table[0x4D /*DIK_NUMPAD6*/] = VK_NUMPAD6;
        table[0x47 /*DIK_NUMPAD7*/] = VK_NUMPAD7;
        table[0x48 /*DIK_NUMPAD8*/] = VK_NUMPAD8;
        table[0x49 /*DIK_NUMPAD9*/] = VK_NUMPAD9;
        table[0x4A /*DIK_SUBTRACT*/] = VK_SUBTRACT;
        table[0x4E /*DIK_ADD*/] = VK_ADD;
        table[0x37 /*DIK_MULTIPLY*/] = VK_MULTIPLY;
        table[0xB5 /*DIK_DIVIDE*/] = VK_DIVIDE;
        table[0x53 /*DIK_DECIMAL*/] = VK_DECIMAL;
        // ※ NUMPAD Enter は DIKで 0x9C。VKは VK_RETURN と同じ扱いになる点に注意
        table[0x9C /*DIK_NUMPADENTER*/] = VK_RETURN;
        // --- OEMキー(記号系) ---
        table[0x0D /*DIK_MINUS*/] = VK_OEM_MINUS;   // '-' '_'
        table[0x0C /*DIK_EQUALS*/] = VK_OEM_PLUS;   // '=' '+'
        table[0x1A /*DIK_LBRACKET*/] = VK_OEM_4;    // '[' '{'
        table[0x1B /*DIK_RBRACKET*/] = VK_OEM_6;    // ']' '}'
        table[0x2B /*DIK_BACKSLASH*/] = VK_OEM_5;   // '\\' '|'
        table[0x27 /*DIK_SEMICOLON*/] = VK_OEM_1;   // ';' ':'
        table[0x28 /*DIK_APOSTROPHE*/] = VK_OEM_7;  // '\'' '"'
        table[0x33 /*DIK_COMMA*/] = VK_OEM_COMMA;   // ',' '<'
        table[0x34 /*DIK_PERIOD*/] = VK_OEM_PERIOD; // '.' '>'
        table[0x35 /*DIK_SLASH*/] = VK_OEM_2;       // '/' '?'
        table[0x29 /*DIK_GRAVE*/] = VK_OEM_3;       // '`' '~'
        // --- 日本語配列系 ---
        table[0x7B /*DIK_CONVERT*/] = VK_CONVERT;
        table[0x79 /*DIK_NOCONVERT*/] = VK_NONCONVERT;
        table[0x70 /*DIK_KANA*/] = VK_KANA;
        table[0x73 /*DIK_ROEM_102?*/] = VK_OEM_102; // JISの＼/ろキー相当(環境差あり)
        return table;
    }();
    return kLookupTable[dik];
}

// DIK -> VK 変換(表引き→フォールバック)
uint8_t Keyboard::DIKToVK(uint8_t dik) {
    if (uint8_t vk = LookupVKFromDIK(dik)) {
        return vk;
    }

    // フォールバック：スキャンコード→VK(拡張キー考慮)
    // DIK の拡張系(例: 0xE0 系)は数値が 0x80 以上に出ることが多いので、拡張ビットを与える
    UINT sc = dik;
    if (dik & 0x80u) {
        sc |= 0x100u; // 拡張の保険(必要に応じて調整)
    }
    UINT vk = MapVirtualKeyEx(sc, MAPVK_VSC_TO_VK_EX, GetKeyboardLayout(0));
    return static_cast<uint8_t>(vk);
}

// DIK 版 判定API
bool Keyboard::IsKeyDownDIK(uint8_t dik) const {
    uint8_t vk = DIKToVK(dik);
    return vk ? IsKeyDown(vk) : false;
}
bool Keyboard::IsKeyUpDIK(uint8_t dik) const {
    uint8_t vk = DIKToVK(dik);
    return vk ? IsKeyUp(vk) : false;
}
bool Keyboard::IsKeyPressedDIK(uint8_t dik) const {
    uint8_t vk = DIKToVK(dik);
    return vk ? IsKeyPressed(vk) : false;
}
bool Keyboard::IsKeyReleasedDIK(uint8_t dik) const {
    uint8_t vk = DIKToVK(dik);
    return vk ? IsKeyReleased(vk) : false;
}

} // namespace Irufemi
