#pragma once

#include "Renderer/System/VoxelParticle/VoxelParticleSystem.h"
#include <cstdint>
#include <vector>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include "Core/Math/Vector3Int.h"

namespace Irufemi {

class IrufemiEngine;
struct OBB;

/**
 * @class VoxelParticleManager
 * @brief モデル形状・解像度別のボクセルパーティクルシステムおよびプールを統括管理するクラス
 */
class VoxelParticleManager {
public:
    /// @brief コンストラクタ・デストラクタ
    VoxelParticleManager() = default;
    ~VoxelParticleManager() = default;

    /**
     * @brief Initialize を実行する。
     */
    void Initialize(IrufemiEngine* engine);
    /**
     * @brief Update を実行する。
     */
    void Update(float deltaTime);
    /**
     * @brief Draw を実行する。
     */
    void Draw();
    /**
     * @brief Clear を実行する。
     */
    void Clear();

    /**
     * @brief 終了処理（全ボクセルシステムの非同期タスク完了待機と安全破棄）
     */
    void Finalize();

    /**
     * @brief シーン開始前に基本モデルやComputeパイプラインを事前ウォームアップする
     */
    void WarmUp();

    /**
     * @struct EmitterHandle
     * @brief ボクセルパーティクルエミッターを一意に識別・操作するための不透明ハンドル (Opaque Handle)
     */
    struct EmitterHandle {
        uint32_t systemId = 0;          ///< システム一意ID（0は無効値）
        uint16_t emitterIndex = 0xFFFF; ///< スロット番号
        uint16_t generation = 0;        ///< スロット世代番号（解放・再利用の検知用）

        /**
         * @brief 有効なハンドルかどうかを判定する。
         * @return 判定結果 (true/false)
         */
        bool IsValid() const {
            return systemId != 0 && emitterIndex != 0xFFFF;
        }

        /// @brief ハンドルの等価・非等価比較演算子
        bool operator==(const EmitterHandle& other) const {
            return systemId == other.systemId && emitterIndex == other.emitterIndex && generation == other.generation;
        }
        bool operator!=(const EmitterHandle& other) const {
            return !(*this == other);
        }
    };

    /**
     * @brief 指定したモデルと解像度に対するシステムを取得し、エミッター（インスタンス）を登録する
     */
    EmitterHandle RegisterEmitter(const std::string& modelName, const Irufemi::Vector3Int& resolution);

    /**
     * @brief 登録したエミッターを解放する
     */
    void UnregisterEmitter(const EmitterHandle& handle);

    /**
     * @brief エミッターデータを更新する
     */
    void UpdateEmitterData(const EmitterHandle& handle, const VoxelEmitter& data);
    /**
     * @brief EmitterData を値コピーで取得する（スレッドセーフ）。
     * @return 取得された EmitterData
     */
    VoxelEmitter GetEmitterData(const EmitterHandle& handle) const;

    /**
     * @brief 事前に指定されたモデルのパーティクルシステムをロード・確保する
     * @param[in] modelName 対象モデルパス
     * @param[in] resolution ボクセル解像度
     * @param[in] preAllocateCount 将来のプール容量ヒント用予約引数（現状はシステム単位の固定上限を使用）
     */
    void ReservePool(const std::string& modelName, const Irufemi::Vector3Int& resolution,
                     [[maybe_unused]] int32_t preAllocateCount = 1000);

    /**
     * @brief 全ての登録済みボクセルシステムがロード・初期化完了しているかを判定する
     */
    bool IsAllReady() const;

    /**
     * @brief 登録済みの全ボクセルシステムの初期化（ボクセル化＋GPUリソース確保）をロード画面中に同期完了させる
     */
    void EnsureAllInitialized();

    /**
     * @brief その場での爆発エフェクトを発生させる
     */
    void PlayExplosion(const std::string& modelName, const Irufemi::Vector3& worldPos, const Irufemi::Vector3& velocity,
                       const Irufemi::Vector3& rotate, const Irufemi::Vector3& scale, const VoxelEmitter& params,
                       const Irufemi::Vector3Int& resolution);

    /// @brief 現在稼働しているボクセルパーティクルシステムの数を取得する
    /// @return アクティブなシステム数
    uint32_t GetActiveSystemCount() const {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        return static_cast<uint32_t>(systems_.size());
    }
    /// @brief 使用中の全ボクセルエミッター数を取得する
    /// @return 使用中エミッターの総数
    uint32_t GetTotalEmittersUsed() const {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        uint32_t count = 0;
        for (const auto& pair : systems_) {
            if (pair.second) {
                count += pair.second->nextIndex - static_cast<uint32_t>(pair.second->freeIndices.size());
            }
        }
        return count;
    }

private:
    VoxelParticleManager(const VoxelParticleManager&) = delete;
    VoxelParticleManager& operator=(const VoxelParticleManager&) = delete;
    VoxelParticleManager(VoxelParticleManager&&) = delete;
    VoxelParticleManager& operator=(VoxelParticleManager&&) = delete;

    /**
     * @struct SystemKey
     * @brief ボクセルパーティクルシステムを識別するための複合キー（モデル名・ボクセル解像度）
     */
    struct SystemKey {
        std::string modelName;
        Irufemi::Vector3Int resolution;

        /// @brief キーの等価比較演算子
        bool operator==(const SystemKey& other) const {
            return modelName == other.modelName && resolution.x == other.resolution.x &&
                   resolution.y == other.resolution.y && resolution.z == other.resolution.z;
        }
    };

    /**
     * @struct OneShotEmitter
     * @brief 一定時間経過後に自動終了するワンショット発生器のハンドルと残時間情報
     */
    struct OneShotEmitter {
        EmitterHandle handle;
        float emitTimer;
        float lifeTimer;
    };

    /**
     * @struct SystemKeyHasher
     * @brief SystemKey を unordered_map のキーとして使用するためのハッシュファンクタ
     */
    struct SystemKeyHasher {
        /// @brief SystemKey のハッシュ値を計算する
        /// @param[in] k 対象キー
        /// @return 計算されたハッシュ値
        std::size_t operator()(const SystemKey& k) const {
            std::size_t seed = std::hash<std::string>()(k.modelName);
            auto hashCombine = [](std::size_t& s, int32_t v) {
                s ^= std::hash<int32_t>()(v) + 0x9e3779b9 + (s << 6) + (s >> 2);
            };
            hashCombine(seed, k.resolution.x);
            hashCombine(seed, k.resolution.y);
            hashCombine(seed, k.resolution.z);
            return seed;
        }
    };

    /**
     * @struct SystemContext
     * @brief 管理IDとVoxelParticleSystemインスタンスを紐付けるコンテキスト構造体
     */
    struct SystemContext {
        uint32_t systemId = 0;
        std::unique_ptr<VoxelParticleSystem> system;
        std::vector<uint32_t> freeIndices;
        std::vector<uint16_t> slotGenerations;
        uint32_t nextIndex = 0;
    };

    mutable std::recursive_mutex mutex_;
    /**
     * @brief モデル×解像度ごとのシステムコンテキスト（Rehash 時のアドレス不変性を保証するため unique_ptr 管理）
     */
    std::unordered_map<SystemKey, std::unique_ptr<SystemContext>, SystemKeyHasher> systems_;
    /**
     * @brief システムIDからシステムコンテキストへの高速逆引きマップ (O(1) 解除・更新用、非所有ポインタ)
     */
    std::unordered_map<uint32_t, SystemContext*> idLookup_;
    uint32_t nextSystemId_ = 1;
    std::vector<OneShotEmitter> oneShots_;
    IrufemiEngine* engine_ = nullptr;
};

} // namespace Irufemi
