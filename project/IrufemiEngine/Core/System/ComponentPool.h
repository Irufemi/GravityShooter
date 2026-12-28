#pragma once
#include <memory>
#include <vector>
#include <array>
#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <functional>
#include <cstddef>
#include <new>

namespace Irufemi {

/**
 * @class ComponentPool
 * @brief コンポーネントを連続したメモリ領域に配置する（DOD）ためのチャンクベース・メモリプール
 * @tparam T 対象となるコンポーネントの型
 * @tparam ChunkSize 1つのチャンク（ブロック）に格納する要素数。デフォルトは1024。
 */
template <typename T, size_t ChunkSize = 1024> class ComponentPool {
public:
    /**
     * @brief Instance を取得する。
     * @return 取得された Instance
     */
    static ComponentPool& GetInstance() {
        static ComponentPool instance;
        return instance;
    }

    /**
     * @brief プールからメモリを確保し、コンポーネントを生成する
     * @return 確保されたコンポーネントの shared_ptr（カスタムデリータ付き）
     */
    template <typename... Args> std::shared_ptr<T> Create(Args&&... args) {
        std::unique_lock<std::shared_mutex> lock(mutex_);

        // フリーリストから O(1) で空きスロットを取得
        if (!freeList_.empty()) {
            Slot slot = freeList_.back();
            freeList_.pop_back();

            auto& chunk = chunks_[slot.chunkIdx];
            T* ptr = nullptr;
            try {
                ptr = new (&chunk->data[slot.itemIdx]) T(std::forward<Args>(args)...);
            } catch (...) {
                freeList_.push_back(slot);
                throw;
            }
            chunk->active[slot.itemIdx] = true;

            std::weak_ptr<std::atomic<bool>> weakAlive = aliveToken_;
            return std::shared_ptr<T>(ptr, [weakAlive, slot](T* p) {
                if (auto alive = weakAlive.lock(); alive && alive->load(std::memory_order_acquire)) {
                    ComponentPool::GetInstance().Free(slot.chunkIdx, slot.itemIdx, p);
                }
            });
        }

        // 全チャンクが埋まっていれば新しいチャンクを追加
        auto newChunk = std::make_unique<Chunk>();
        size_t newChunkIdx = chunks_.size();
        chunks_.push_back(std::move(newChunk));

        // 残りのスロットをフリーリストに追加（逆順で追加しインデックスの若い順に取り出せるようにする）
        for (size_t i = ChunkSize - 1; i >= 1; --i) {
            freeList_.push_back({newChunkIdx, i});
        }

        T* ptr = nullptr;
        try {
            ptr = new (&chunks_[newChunkIdx]->data[0]) T(std::forward<Args>(args)...);
        } catch (...) {
            freeList_.push_back({newChunkIdx, 0});
            throw;
        }
        chunks_[newChunkIdx]->active[0] = true;

        std::weak_ptr<std::atomic<bool>> weakAlive = aliveToken_;
        return std::shared_ptr<T>(ptr, [weakAlive, newChunkIdx](T* p) {
            if (auto alive = weakAlive.lock(); alive && alive->load(std::memory_order_acquire)) {
                ComponentPool::GetInstance().Free(newChunkIdx, 0, p);
            }
        });
    }

    /**
     * @brief 確保されている全てのコンポーネントに対して一括で処理を行う（DODのコア）
     * @details メモリが連続配置されているため、CPUキャッシュ効率が向上します。
     *          std::shared_lock により非同期ロード等の Create/Free とのデータ競合を防止します。
     * @note コールバック関数 f の内部から同一プールの Create() / Free()
     * を再帰的に呼び出さないでください（デッドロック防止）。
     */
    template <typename Func> void ForEach(Func f) {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        for (auto& chunk : chunks_) {
            for (size_t i = 0; i < ChunkSize; ++i) {
                if (chunk->active[i]) {
                    f(*std::launder(reinterpret_cast<T*>(&chunk->data[i])));
                }
            }
        }
    }

private:
    /// @brief コンストラクタ・デストラクタ（確保済み要素を破棄して解放する）
    ComponentPool() = default;
    ~ComponentPool() {
        // 静的破棄順序によりプールが先に解体された場合でも、残存 shared_ptr のカスタムデリータが
        // 破棄済みプールへアクセスしないよう生存トークンを無効化する
        if (aliveToken_) {
            aliveToken_->store(false, std::memory_order_release);
        }
        // プール破棄時の処理（念のため強制的にデストラクタを呼ぶ）
        std::unique_lock<std::shared_mutex> lock(mutex_);
        for (auto& chunk : chunks_) {
            for (size_t i = 0; i < ChunkSize; ++i) {
                if (chunk->active[i]) {
                    std::launder(reinterpret_cast<T*>(&chunk->data[i]))->~T();
                    chunk->active[i] = false;
                }
            }
        }
        freeList_.clear();
    }

    ComponentPool(const ComponentPool&) = delete;
    ComponentPool& operator=(const ComponentPool&) = delete;

    /**
     * @brief shared_ptrの参照カウントが0になった時に呼ばれ、メモリを解放状態にする
     */
    void Free(size_t chunkIdx, size_t itemIdx, T* p) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        if (chunkIdx >= chunks_.size() || !chunks_[chunkIdx] || !chunks_[chunkIdx]->active[itemIdx]) {
            return; // 既に破棄済み、またはプール終了時の範囲外アクセス・多重デストラクトを防ぐ
        }
        p->~T(); // デストラクタを明示的に呼び出す
        chunks_[chunkIdx]->active[itemIdx] = false;
        freeList_.push_back({chunkIdx, itemIdx});
    }

    /**
     * @struct Chunk
     * @brief コンポーネントを連続メモリ領域に格納する固定サイズブロック（Placement New用）
     */
    struct Chunk {
        // std::vectorだと再配置でポインタが無効化されるため、
        // Placement new 用の固定サイズ・未初期化バイト配列（アライメント指定）を使用
        alignas(T) std::byte data[ChunkSize][sizeof(T)];
        bool active[ChunkSize] = {false};
    };

    /**
     * @struct Slot
     * @brief チャンク内のコンポーネント格納位置（チャンク番号と要素番号）
     */
    struct Slot {
        size_t chunkIdx;
        size_t itemIdx;
    };

    std::vector<std::unique_ptr<Chunk>> chunks_;
    std::vector<Slot> freeList_;
    std::shared_mutex mutex_;
    std::shared_ptr<std::atomic<bool>> aliveToken_ = std::make_shared<std::atomic<bool>>(true);
};

/**
 * @brief 指定したコンポーネントがComponentPoolを使用するかどうかを判定するトレイト
 * @details プール対応させたいコンポーネントのヘッダで、この構造体を特殊化（std::true_type）してください。
 */
template <typename T> struct IsPooledComponent : std::false_type {};

class TransformComponent;
/**
 * @struct IsPooledComponent<TransformComponent>
 * @brief TransformComponent をコンポーネントプール対象として有効化する型特性特殊化
 */
template <> struct IsPooledComponent<TransformComponent> : std::true_type {};

} // namespace Irufemi
