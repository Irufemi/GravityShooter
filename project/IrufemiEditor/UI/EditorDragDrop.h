#pragma once

#ifdef EditorMode

/**
 * @namespace EditorDragDrop
 * @brief エディタ内のドラッグ＆ドロップで使用するペイロード識別子
 */
namespace EditorDragDrop {
constexpr const char* kPayloadGameObject = "GAMEOBJECT";
constexpr const char* kPayloadAssetPath = "DND_ASSET_PATH";
} // namespace EditorDragDrop

#endif // EditorMode
