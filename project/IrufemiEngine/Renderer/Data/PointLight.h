#pragma once

#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include <cstdint>

namespace Irufemi {

/**
 * @struct PointLight
 * @brief 点光源（ポイントライト）のGPU転送用パラメータ構造体
 */
struct PointLight {
    //!< ライトの色
    Vector4 color;
    //!< ライトの位置
    Vector3 position;
    //!< 輝度
    float intensity;
    //!< ライトの影響範囲
    float radius;
    //!< 減衰率
    float decay;
    //!< 有効フラグ
    int32_t isActive;

    //!< 16byteアラインメント用パディング
    float padding = 0.0f;
};

static_assert(sizeof(PointLight) == 48, "PointLight size mismatch with HLSL");

} // namespace Irufemi