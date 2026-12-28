#pragma once
#include <cstdint>

namespace Irufemi {
/**
 * @struct Vector3Int
 * @brief 3次元整数ベクトル（グリッド座標・解像度用）
 */
struct Vector3Int {
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;

    /// @brief 等値・非等値比較演算子
    constexpr bool operator==(const Vector3Int& other) const noexcept {
        return x == other.x && y == other.y && z == other.z;
    }

    constexpr bool operator!=(const Vector3Int& other) const noexcept {
        return !(*this == other);
    }

    /// @brief 複合代入演算子（加算・減算）
    constexpr Vector3Int& operator+=(const Vector3Int& rhs) noexcept {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        return *this;
    }

    constexpr Vector3Int& operator-=(const Vector3Int& rhs) noexcept {
        x -= rhs.x;
        y -= rhs.y;
        z -= rhs.z;
        return *this;
    }
};

/// @brief 3次元整数ベクトルの加算・減算演算子
[[nodiscard]] constexpr inline Vector3Int operator+(const Vector3Int& lhs, const Vector3Int& rhs) noexcept {
    Vector3Int result = lhs;
    return result += rhs;
}

[[nodiscard]] constexpr inline Vector3Int operator-(const Vector3Int& lhs, const Vector3Int& rhs) noexcept {
    Vector3Int result = lhs;
    return result -= rhs;
}
} // namespace Irufemi
