#pragma once

#include <cstdint>
#include <string>

/**
 * @brief アセットクッキング機能の有効化フラグ
 * @details Shipping (Release) ビルドからオフラインクッカー・圧縮ツール依存（DirectXTex OpenMP 等）を完全分離する。
 */
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
#define IRUFEMI_WITH_ASSET_COOKER 1
#else
#define IRUFEMI_WITH_ASSET_COOKER 0
#endif

namespace Irufemi {

/**
 * @struct AssetCookStats
 * @brief オフラインアセットクッキングの実行結果統計
 */
struct AssetCookStats {
    uint32_t totalScanned = 0; ///< 検出した対象テクスチャ総数
    uint32_t cookedBC7 = 0;    ///< BC7 圧縮 + ミップ済み DDS として生成した枚数
    uint32_t cookedRaw = 0;    ///< 非圧縮 + ミップ済み DDS として生成した枚数
    uint32_t skipped = 0;      ///< 最新キャッシュ済みのためスキップした枚数
    uint32_t failed = 0;       ///< 変換に失敗した枚数
    double elapsedSec = 0.0;   ///< 総所要時間（秒）
};

/**
 * @class AssetCooker
 * @brief 元アセット（JPG/PNG/TGA/BMP）をランタイム最適化済み DDC（BC7 圧縮 + ミップ済み .mip.dds）へ
 *        事前変換（オフラインクッキング）するユーティリティクラス
 */
class AssetCooker {
public:
    /**
     * @brief 指定フォルダ配下のテクスチャを一括で DDC (.mip.dds) へクッキングする
     * @param[in] rootFolder 走査対象のルートフォルダ（例: "resources/"）
     * @param[in] forceRecook true の場合、既存キャッシュを無視してすべて再生成する
     * @return クッキング結果統計
     */
    static AssetCookStats CookTextures(const std::string& rootFolder = "resources/", bool forceRecook = false);
};

} // namespace Irufemi
