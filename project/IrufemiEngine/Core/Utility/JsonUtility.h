#pragma once

#include <nlohmann/json.hpp>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <fstream>
#include <filesystem>
#include <iostream>
#include "Core/Utility/Log.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"

namespace Irufemi {
/**
 * @brief プロジェクト全体で一元管理される JSON 型エイリアス
 */
using Json = nlohmann::json;

/**
 * @namespace Irufemi::JsonUtility
 * @brief nlohmann/json を用いた数学型（Vector/Matrix等）のシリアライズ・ファイル保存・読込支援名前空間
 */
namespace JsonUtility {

/**
 * @brief Vector2 を JSON に変換する
 */
inline nlohmann::json ToJson(const Irufemi::Vector2& v) {
    return nlohmann::json::array({v.x, v.y});
}

/**
 * @brief JSON から Vector2 に変換する
 */
inline Irufemi::Vector2 ToVector2(const nlohmann::json& j,
                                  const Irufemi::Vector2& defaultValue = Irufemi::Vector2(0.0f, 0.0f)) {
    if (j.is_array() && j.size() >= 2 && j[0].is_number() && j[1].is_number()) {
        return Irufemi::Vector2(j[0].get<float>(), j[1].get<float>());
    }
    return defaultValue;
}

/**
 * @brief Vector3 を JSON に変換する
 */
inline nlohmann::json ToJson(const Irufemi::Vector3& v) {
    return nlohmann::json::array({v.x, v.y, v.z});
}

/**
 * @brief JSON から Vector3 に変換する
 */
inline Irufemi::Vector3 ToVector3(const nlohmann::json& j,
                                  const Irufemi::Vector3& defaultValue = Irufemi::Vector3(0.0f, 0.0f, 0.0f)) {
    if (j.is_array() && j.size() >= 3 && j[0].is_number() && j[1].is_number() && j[2].is_number()) {
        return Irufemi::Vector3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
    }
    return defaultValue;
}

/**
 * @brief Vector4 を JSON に変換する
 */
inline nlohmann::json ToJson(const Irufemi::Vector4& v) {
    return nlohmann::json::array({v.x, v.y, v.z, v.w});
}

/**
 * @brief JSON から Vector4 に変換する
 */
inline Irufemi::Vector4 ToVector4(const nlohmann::json& j,
                                  const Irufemi::Vector4& defaultValue = Irufemi::Vector4(0.0f, 0.0f, 0.0f, 0.0f)) {
    if (j.is_array() && j.size() >= 4 && j[0].is_number() && j[1].is_number() && j[2].is_number() && j[3].is_number()) {
        return Irufemi::Vector4(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>());
    }
    return defaultValue;
}

/**
 * @brief ファイルからJSONを安全に読み込む
 * @param filepath 読み込み対象のファイルパス
 * @param[out] outJson 読み込んだJSONを格納するオブジェクト
 * @return 読み込みおよびパースに成功した場合は true
 */
inline bool LoadFromFile(const std::string& filepath, nlohmann::json& outJson) {
    try {
        std::filesystem::path path(filepath);
        if (!std::filesystem::exists(path)) {
            return false;
        }

        std::ifstream file(path);
        if (!file.is_open()) {
            return false;
        }

        file >> outJson;
        file.close();
        return true;
    } catch (const std::exception& e) {
        Log::OutPutLog(std::cerr,
                       "[JsonUtility] LoadFromFile failed (" + filepath + "): " + std::string(e.what()) + "\n");
        return false;
    }
}

/**
 * @brief JSON ツリー内の浮動小数点値を再帰的に正規化する
 * @details
 * - `-0.0` を `0.0` に正規化する。
 * - `float` から `double` へ暗黙昇格された値（`static_cast<double>(static_cast<float>(d)) == d`）のみを対象に、
 *   C++17 `std::to_chars`（MSVC STL では Ryū アルゴリズム）で `float` としての最短ラウンドトリップ 10 進表記へ変換し、
 *   `double` へ戻すことで `1.8f -> 1.7999999523162842` のような昇格ノイズを除去する。
 * - `double` 固有の高精度値は変更せず、変換後も `static_cast<float>(clean) == f` を検証してビット一致を保証する。
 * @param[in,out] j 正規化対象の JSON ノード
 */
inline void NormalizeFloatPrecision(nlohmann::json& j) {
    if (j.is_number_float()) {
        const double d = j.get<double>();
        if (!std::isfinite(d)) {
            Log::OutPutLog(
                std::cerr,
                "[JsonUtility] Warning: Non-finite floating-point value (NaN/Inf) detected during serialization.\n");
            return;
        }
        if (d == 0.0) {
            j = 0.0;
            return;
        }

        const float f = static_cast<float>(d);
        if (static_cast<double>(f) != d) {
            return;
        }

        char buffer[32];
        const auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), f);
        if (ec == std::errc()) {
            double clean = 0.0;
            const auto [fPtr, fEc] = std::from_chars(buffer, ptr, clean);
            if (fEc == std::errc() && fPtr == ptr && static_cast<float>(clean) == f) {
                j = clean;
            }
        }
    } else if (j.is_array()) {
        for (auto& elem : j) {
            NormalizeFloatPrecision(elem);
        }
    } else if (j.is_object()) {
        for (auto& [key, val] : j.items()) {
            NormalizeFloatPrecision(val);
        }
    }
}

/**
 * @brief 2 つの JSON 値を浮動小数点の許容誤差を考慮して再帰的に比較する
 * @details
 * Prefab 差分判定などで、`float` 昇格誤差や三角関数往復誤差による誤った不一致検知を防ぐ。
 * 数値型同士（整数・浮動小数点の混在を含む）は `double` として差の絶対値が `epsilon` 以下であれば一致とみなす。
 * @param a 比較対象 A
 * @param b 比較対象 B
 * @param epsilon 数値比較時の許容誤差（デフォルト: 1e-5）
 * @return 実質的に等しい場合は true
 */
inline bool NearlyEqual(const nlohmann::json& a, const nlohmann::json& b, double epsilon = 1e-5) {
    if (a.is_number() && b.is_number()) {
        const double da = a.get<double>();
        const double db = b.get<double>();
        if (!std::isfinite(da) || !std::isfinite(db)) {
            return false;
        }
        return std::abs(da - db) <= epsilon;
    }
    if (a.type() != b.type()) {
        return false;
    }
    if (a.is_array()) {
        if (a.size() != b.size()) {
            return false;
        }
        for (size_t i = 0; i < a.size(); ++i) {
            if (!NearlyEqual(a[i], b[i], epsilon)) {
                return false;
            }
        }
        return true;
    }
    if (a.is_object()) {
        if (a.size() != b.size()) {
            return false;
        }
        for (const auto& [key, val] : a.items()) {
            auto it = b.find(key);
            if (it == b.end() || !NearlyEqual(val, it.value(), epsilon)) {
                return false;
            }
        }
        return true;
    }
    return a == b;
}

/**
 * @brief JSON を文字列へ整形出力する（浮動小数点の昇格ノイズ正規化オプション付き）
 * @param json 出力対象の JSON オブジェクト
 * @param indent インデント幅（-1 で最小化、デフォルトは 2）
 * @param normalizeFloats true の場合、出力前に float 昇格ノイズと -0.0 を正規化する
 * @return シリアライズされた JSON 文字列
 */
inline std::string Dump(const nlohmann::json& json, int32_t indent = 2, bool normalizeFloats = true) {
    if (normalizeFloats) {
        nlohmann::json normalized = json;
        NormalizeFloatPrecision(normalized);
        return (indent >= 0) ? normalized.dump(indent) : normalized.dump();
    }
    return (indent >= 0) ? json.dump(indent) : json.dump();
}

/**
 * @brief JSONをファイルに安全に保存する（必要に応じて親ディレクトリを自動生成）
 * @param filepath 保存先のファイルパス
 * @param json 保存するJSONオブジェクト
 * @param indent インデント幅（-1 で最小化、デフォルトは 2）
 * @param normalizeFloats true の場合、保存前に float 昇格ノイズと -0.0 を正規化する
 * @return 保存に成功した場合は true
 */
inline bool SaveToFile(const std::string& filepath, const nlohmann::json& json, int32_t indent = 2,
                       bool normalizeFloats = true) {
    std::filesystem::path path(filepath);
    std::filesystem::path tempPath = path;
    tempPath += ".tmp";

    try {
        std::filesystem::path dir = path.parent_path();
        if (!dir.empty() && !std::filesystem::exists(dir)) {
            std::filesystem::create_directories(dir);
        }

        // Safe Write: 一時ファイルへ完全書き出し後にアトミック置換し、途中クラッシュによるファイル破損を防止する
        {
            std::ofstream file(tempPath, std::ios::out | std::ios::trunc);
            if (!file.is_open()) {
                return false;
            }

            file << Dump(json, indent, normalizeFloats) << '\n';
            file.flush();
            if (!file.good()) {
                file.close();
                std::error_code ec;
                std::filesystem::remove(tempPath, ec);
                return false;
            }
        }

        std::error_code ec;
        std::filesystem::rename(tempPath, path, ec);
        if (ec) {
            std::error_code removeEc;
            std::filesystem::remove(path, removeEc);
            ec.clear();
            std::filesystem::rename(tempPath, path, ec);
        }
        if (ec) {
            std::error_code removeEc;
            std::filesystem::remove(tempPath, removeEc);
            Log::OutPutLog(std::cerr,
                           "[JsonUtility] SaveToFile rename failed (" + filepath + "): " + ec.message() + "\n");
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        std::error_code ec;
        std::filesystem::remove(tempPath, ec);
        Log::OutPutLog(std::cerr,
                       "[JsonUtility] SaveToFile failed (" + filepath + "): " + std::string(e.what()) + "\n");
        return false;
    }
}

} // namespace JsonUtility
} // namespace Irufemi
