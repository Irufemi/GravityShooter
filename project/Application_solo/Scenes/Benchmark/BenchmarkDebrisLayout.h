#pragma once

#include "Core/Math/Vector3.h"
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/JsonUtility.h"
#include <cstdint>
#include <random>
#include <string>
#include <vector>

/**
 * @struct BenchmarkDebrisVariation
 * @brief DebrisPalette.json から読み込むベンチマーク用ガレキバリエーション定義
 */
struct BenchmarkDebrisVariation {
    std::string id;
    std::string modelPath;
    int32_t spawnWeight = 25;
};

/**
 * @struct BenchmarkDebrisInstanceDesc
 * @brief 全比較ケースで完全に同一条件を再現するための1体あたりの初期配置データ
 */
struct BenchmarkDebrisInstanceDesc {
    uint32_t variationIndex = 0;
    Irufemi::Vector3 position{};
    Irufemi::Vector3 rotation{};
    Irufemi::Vector3 scale{1.0f, 1.0f, 1.0f};
    Irufemi::Vector3 rotSpeed{};
};

/**
 * @class BenchmarkDebrisLayout
 * @brief 決定論的乱数シードにより、旧実装・現行実装の全ケースへ完全同一のガレキ配置を提供するユーティリティ
 * @details 既存の DebrisPalette.json と JsonUtility / FileSystem を再利用して実ガレキモデルをロードします。
 */
class BenchmarkDebrisLayout {
public:
    static constexpr uint32_t kDeterministicSeed = 42u;

    /**
     * @brief DebrisPalette.json からガレキバリエーション一覧を読み込む
     * @return バリエーション一覧（読込失敗時は既定モデルへフォールバック）
     */
    static std::vector<BenchmarkDebrisVariation> LoadVariations() {
        std::vector<BenchmarkDebrisVariation> variations;
        nlohmann::json paletteJson;

        const std::string resolvedPath = Irufemi::FileSystem::GetResourcePath("resources/GameData/DebrisPalette.json");
        bool loaded = Irufemi::JsonUtility::LoadFromFile(resolvedPath, paletteJson);
        if (!loaded) {
            loaded = Irufemi::JsonUtility::LoadFromFile("resources/GameData/DebrisPalette.json", paletteJson);
        }

        if (loaded && paletteJson.contains("variations") && paletteJson["variations"].is_array()) {
            for (const auto& v : paletteJson["variations"]) {
                BenchmarkDebrisVariation var;
                var.id = v.value("id", "debris");
                var.modelPath = v.value("modelPath", "");
                var.spawnWeight = v.value("spawnWeight", 25);
                if (!var.modelPath.empty()) {
                    variations.push_back(std::move(var));
                }
            }
        }

        // フォールバック（万一JSON不在時でもベンチマークを継続可能にする）
        if (variations.empty()) {
            variations.push_back({"debris_generic", "resources/model/Debris/Generic/Debris_Generic.obj", 100});
        }
        return variations;
    }

    /**
     * @brief 指定オブジェクト数分の決定論的初期配置を生成する
     * @param[in] count 生成するオブジェクト数
     * @param[in] variations バリエーション定義一覧
     * @param[in] seed 乱数シード（既定: 42）
     * @return 初期配置データ配列
     */
    static std::vector<BenchmarkDebrisInstanceDesc> Generate(uint32_t count,
                                                             const std::vector<BenchmarkDebrisVariation>& variations,
                                                             uint32_t seed = kDeterministicSeed) {
        std::vector<BenchmarkDebrisInstanceDesc> list;
        list.reserve(count);

        std::mt19937 rng(seed);
        // 視錐台内（前方）と視錐台外（左右・後方）が約6:4で混在する現実的な空間分布
        std::uniform_real_distribution<float> distX(-110.0f, 110.0f);
        std::uniform_real_distribution<float> distY(-45.0f, 65.0f);
        std::uniform_real_distribution<float> distZ(-95.0f, 180.0f);
        std::uniform_real_distribution<float> distRot(0.0f, 6.2831853f);
        std::uniform_real_distribution<float> distScale(0.65f, 1.55f);
        std::uniform_real_distribution<float> distRotSpd(-1.2f, 1.2f);

        std::vector<int32_t> weights;
        weights.reserve(variations.size());
        for (const auto& v : variations) {
            weights.push_back((v.spawnWeight > 0) ? v.spawnWeight : 1);
        }
        std::discrete_distribution<uint32_t> distVar(weights.begin(), weights.end());

        for (uint32_t i = 0; i < count; ++i) {
            BenchmarkDebrisInstanceDesc desc{};
            desc.variationIndex = variations.empty() ? 0u : distVar(rng);
            desc.position = {distX(rng), distY(rng), distZ(rng)};
            desc.rotation = {distRot(rng), distRot(rng), distRot(rng)};
            const float s = distScale(rng);
            desc.scale = {s, s, s};
            desc.rotSpeed = {distRotSpd(rng), distRotSpd(rng), distRotSpd(rng)};
            list.push_back(desc);
        }

        return list;
    }
};
