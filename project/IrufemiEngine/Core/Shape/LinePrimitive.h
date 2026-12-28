#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"

namespace Irufemi {
/**
 * @struct Line
 * @brief 3D空間上の無限直線（始点と方向ベクトル）
 */
struct Line {
    Vector3 origin; //!< 始点
    Vector3 diff;   //!< 終点への差分ベクトル
};

/**
 * @struct Ray
 * @brief 3D空間上の半直線（レイキャスト判定用）
 */
struct Ray {
    Vector3 origin; //!< 始点
    Vector3 diff;   //!< 終点への差分ベクトル
};

/**
 * @struct Segment2D
 * @brief 2D空間上の線分（始点と終点）
 */
struct Segment2D {
    Vector2 origin; ///< 始点座標
    Vector2 end;    ///< 終点座標
};

/**
 * @struct Segment
 * @brief 3D空間上の線分（始点と終点への差分ベクトル）
 */
struct Segment {
    Vector3 origin; //!< 始点
    Vector3 diff;   //!< 終点への差分ベクトル
};

} // namespace Irufemi
