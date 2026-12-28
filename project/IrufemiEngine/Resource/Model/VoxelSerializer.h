#pragma once

#include "Resource/Model/Data/VoxelizedModel.h"
#include <cstdint>
#include <string>

namespace Irufemi {

/**
 * @class VoxelSerializer
 * @brief VoxelizedModel のバイナリキャッシュ（.voxel.ibin）の読み書きを行うシリアライザ
 * @details ModelSerializer と同一の Derived Data Cache (DDC) 規約に従い、
 *          マジックナンバー・バージョン・元モデル更新日時・解像度を検証します。
 */
class VoxelSerializer {
public:
    static constexpr uint32_t kMagicNumber = 0x4C585649; // "IVXL"
    static constexpr uint32_t kVersion = 1;

    /**
     * @struct Header
     * @brief ボクセルキャッシュファイル先頭のマジック番号・バージョンヘッダ
     */
    struct Header {
        uint32_t magic = 0;
        uint32_t version = 0;
        uint64_t sourceLastWriteTime = 0;
        Vector3Int resolution{};
        Vector3 aabbMin{};
        Vector3 aabbMax{};
        uint32_t voxelCount = 0;
    };

    /**
     * @brief VoxelizedModel をバイナリキャッシュファイルへアトミックに書き出す
     * @param[in] filepath 出力先ファイルパス（.voxel.ibin）
     * @param[in] model 書き出すボクセルモデル
     * @param[in] sourceLastWriteTime 元モデルファイルの最終更新日時
     * @return 成功した場合 true
     */
    static bool Serialize(const std::string& filepath, const VoxelizedModel& model, uint64_t sourceLastWriteTime);

    /**
     * @brief バイナリキャッシュファイルから VoxelizedModel を読み込む
     * @param[in] filepath 読み込むファイルパス（.voxel.ibin）
     * @param[in] expectedResolution 期待する解像度（不一致時は失敗扱い）
     * @param[in] expectedSourceLwt 期待する元モデル最終更新日時（0 の場合は日時検証をスキップ）
     * @param[out] outModel 読み込んだデータの格納先
     * @return 検証を通過し読み込みに成功した場合 true
     */
    static bool Deserialize(const std::string& filepath, const Vector3Int& expectedResolution,
                            uint64_t expectedSourceLwt, VoxelizedModel& outModel);
};

} // namespace Irufemi
