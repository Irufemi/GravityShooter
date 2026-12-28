#pragma once

#include "Core/Math/Vector3.h"

namespace Irufemi {
/**
 * @struct Triangle
 * @brief 3D空間上の三角形プリミティブ（3頂点座標）
 */
struct Triangle {

    Vector3 vertices_[3]{};
};

} // namespace Irufemi
