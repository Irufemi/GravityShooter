#include "Framework/Utility/CVar.h"

// ============================================================================
// EngineCVars.cpp
//
// エンジン側の設定項目（Console Variables）を一元管理するファイルです。
// 初期化順序を保証し、どこにどんな設定があるかを一覧化するため、
// ここでマクロを用いて一括定義します。
// ============================================================================

// --- Display Settings ---
DEFINE_CVAR_INT("r.DisplayMode", 0, "Display Mode (0=Windowed, 1=Borderless)");
DEFINE_CVAR_BOOL("r.VSync", true, "Enable Vertical Synchronization");

// --- Audio Settings (Master, BGM, SE Volume) ---
DEFINE_CVAR_FLOAT("a.MasterVolume", 1.0f, "Master Volume multiplier");
DEFINE_CVAR_FLOAT("a.BGMVolume", 1.0f, "BGM Volume multiplier");
DEFINE_CVAR_FLOAT("a.SEVolume", 1.0f, "SE Volume multiplier");

// --- Input Settings ---
DEFINE_CVAR_FLOAT("i.CursorSpeed", 650.0f, "Gamepad virtual cursor speed in pixels per second");

// --- Developer / Debug Settings ---
DEFINE_CVAR_BOOL("d.ShowFPS", false, "Show FPS counter on screen");
#ifdef EditorMode
DEFINE_CVAR_BOOL("d.DrawPath", true, "Draw spline debug rails, handles, and nodes");
#else
DEFINE_CVAR_BOOL("d.DrawPath", false, "Draw spline debug rails, handles, and nodes");
#endif

// 静的ライブラリのリンク最適化によるシンボル脱落を防止する参照用関数
namespace Irufemi {
void ReferenceEngineCVars() {}
} // namespace Irufemi
