#pragma once

#include "Core/Math/Vector3.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Geometry/AABB.h"
#include <DirectXMath.h>
#include <cmath>
#include <array>

namespace Irufemi {
/**
 * @class OBB
 * @brief Oriented Bounding Box (有向境界箱) を表す構造体
 * @details 任意の回転を持つ直方体の境界を定義し、より精密な衝突判定（ナローフェーズ）に使用されます。
 */
struct OBB {
    /** @brief ボックスの中心座標 */
    Vector3 center{0.0f, 0.0f, 0.0f};

    /** @brief ローカルの各軸方向を表す正規化された3つの基底ベクトル（直交必須） */
    std::array<Vector3, 3> orientations{Vector3{1.0f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f},
                                        Vector3{0.0f, 0.0f, 1.0f}};

    /** @brief 中心から各面までの距離（各軸の長さの半分 / Extents） */
    Vector3 size{1.0f, 1.0f, 1.0f};

    /**
     * @brief OBBを包含する最小のAABBを計算する
     * @return OBBを内包するワールドAABB
     */
    [[nodiscard]] AABB ToAABB() const {
        const DirectX::XMVECTOR c = DirectX::XMVectorSet(center.x, center.y, center.z, 0.0f);
        const DirectX::XMVECTOR rx = DirectX::XMVectorScale(
            DirectX::XMVectorSet(orientations[0].x, orientations[0].y, orientations[0].z, 0.0f), size.x);
        const DirectX::XMVECTOR ry = DirectX::XMVectorScale(
            DirectX::XMVectorSet(orientations[1].x, orientations[1].y, orientations[1].z, 0.0f), size.y);
        const DirectX::XMVECTOR rz = DirectX::XMVectorScale(
            DirectX::XMVectorSet(orientations[2].x, orientations[2].y, orientations[2].z, 0.0f), size.z);
        const DirectX::XMVECTOR extents = DirectX::XMVectorAdd(
            DirectX::XMVectorAdd(DirectX::XMVectorAbs(rx), DirectX::XMVectorAbs(ry)), DirectX::XMVectorAbs(rz));

        DirectX::XMFLOAT3 minF{};
        DirectX::XMFLOAT3 maxF{};
        DirectX::XMStoreFloat3(&minF, DirectX::XMVectorSubtract(c, extents));
        DirectX::XMStoreFloat3(&maxF, DirectX::XMVectorAdd(c, extents));
        return AABB{{minF.x, minF.y, minF.z}, {maxF.x, maxF.y, maxF.z}};
    }

    /**
     * @brief ローカル境界（中心・半サイズ）とワールド行列からワールド空間の OBB を構築する
     * @param[in] localCenter ローカル空間の中心座標
     * @param[in] localHalfSize ローカル空間の半サイズ
     * @param[in] worldMatrix ワールド変換行列
     * @return ワールド空間の OBB
     */
    [[nodiscard]] static OBB FromLocalBounds(const Vector3& localCenter, const Vector3& localHalfSize,
                                             const Matrix4x4& worldMatrix) {
        OBB obb;
        const float w = localCenter.x * worldMatrix.m[0][3] + localCenter.y * worldMatrix.m[1][3] +
                        localCenter.z * worldMatrix.m[2][3] + worldMatrix.m[3][3];
        const float invW = (std::abs(w) > 1e-6f) ? (1.0f / w) : 1.0f;
        obb.center = {
            (localCenter.x * worldMatrix.m[0][0] + localCenter.y * worldMatrix.m[1][0] +
             localCenter.z * worldMatrix.m[2][0] + worldMatrix.m[3][0]) *
                invW,
            (localCenter.x * worldMatrix.m[0][1] + localCenter.y * worldMatrix.m[1][1] +
             localCenter.z * worldMatrix.m[2][1] + worldMatrix.m[3][1]) *
                invW,
            (localCenter.x * worldMatrix.m[0][2] + localCenter.y * worldMatrix.m[1][2] +
             localCenter.z * worldMatrix.m[2][2] + worldMatrix.m[3][2]) *
                invW,
        };

        constexpr float kAxisLengthEpsilon = 0.0001f;
        const Vector3 defaultAxes[3] = {
            {1.0f, 0.0f, 0.0f},
            {0.0f, 1.0f, 0.0f},
            {0.0f, 0.0f, 1.0f},
        };
        float axisLengths[3] = {};
        for (int32_t i = 0; i < 3; ++i) {
            const Vector3 axis = {worldMatrix.m[i][0], worldMatrix.m[i][1], worldMatrix.m[i][2]};
            const float len = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
            axisLengths[i] = len;
            if (len > kAxisLengthEpsilon) {
                obb.orientations[i] = {axis.x / len, axis.y / len, axis.z / len};
            } else {
                obb.orientations[i] = defaultAxes[i];
            }
        }

        obb.size.x = localHalfSize.x * axisLengths[0];
        obb.size.y = localHalfSize.y * axisLengths[1];
        obb.size.z = localHalfSize.z * axisLengths[2];
        return obb;
    }
};
} // namespace Irufemi
