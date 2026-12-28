#pragma once
#include <cstdint>
#include <random>

namespace Irufemi {
/**
 * @class Random
 * @brief スレッドローカルなメルセンヌ・ツイスターを用いた擬似乱数生成ユーティリティクラス
 */
class Random {
private:
    // 各スレッド固有のメルセンヌ・ツイスターエンジン (64bit版)
    static thread_local std::mt19937_64 randomEngine_;

public:
    /**
     * @brief 現在のスレッドの乱数エンジンを再シードする
     */
    static void SeedEngine();
    /**
     * @brief 指定範囲の浮動小数点乱数を生成する
     */
    static float GenerateFloat(float min, float max);
    /**
     * @brief 指定範囲の64bit整数乱数を生成する
     */
    static uint64_t GenerateUint64(uint64_t min, uint64_t max);

    /**
     * @brief 指定範囲の浮動小数点乱数を生成する（後方互換エイリアス）
     */
    static float GeneratorFloat(float min, float max) {
        return GenerateFloat(min, max);
    }
    /**
     * @brief 指定範囲の64bit整数乱数を生成する（後方互換エイリアス）
     */
    static uint64_t GeneratorUint64(uint64_t min, uint64_t max) {
        return GenerateUint64(min, max);
    }
};

} // namespace Irufemi
