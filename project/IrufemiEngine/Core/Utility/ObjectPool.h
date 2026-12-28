#pragma once
#include <vector>
#include <cstdint>
#include <cassert>
#include <functional>
#include <memory>

namespace Irufemi {

/**
 * @class ObjectPool
 * @brief ゼロ・アロケーションを実現する Handle ベースのオブジェクトプール
 *
 * キャッシュラインに最適化された連続メモリ配置と、Generation(世代)管理による安全な不正アクセス防止機能を持ちます。
 * @tparam T プールで管理するオブジェクトの型
 */
template <typename T> class ObjectPool {
public:
    /// @brief 無効なスロットインデックス値
    static constexpr uint32_t kInvalidIndex = 0xFFFFFFFF;

    /// @brief プール内のオブジェクトを安全に指し示すためのハンドル
    struct Handle {
        uint32_t index = kInvalidIndex; ///< スロットのインデックス
        uint32_t generation = 0;        ///< 世代（古いハンドルでのアクセスを防ぐ）

#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
        T* debugPtr = nullptr; ///< エディタ上での視認性・デバッグ用のポインタ
#endif

        /**
         * @brief IsValid かどうかを判定する。
         * @return 判定結果 (true/false)
         */
        bool IsValid() const {
            return index != kInvalidIndex;
        }
        /// @brief 等値・非等値比較演算子
        bool operator==(const Handle& other) const {
            return index == other.index && generation == other.generation;
        }
        bool operator!=(const Handle& other) const {
            return !(*this == other);
        }
    };

    /**
     * @brief プールの初期化
     * @param capacity 最大保持可能数
     * @param factory 初期化時に各要素を構築するためのファクトリ関数（GameObjectのPrefab生成用）
     * @param initialPrewarm
     * 初期生成数（デフォルトは0。Acquire時のオンデマンド遅延生成によりロード時のメインスレッドブロックを完全排除）
     */
    explicit ObjectPool(size_t capacity, std::function<std::shared_ptr<T>()> factory = nullptr,
                        size_t initialPrewarm = 0)
        : factory_(std::move(factory)) {
        // 全スロットを「次の空きスロット番号（nextFree）」で数珠つなぎ（Intrusive Free List）にする。
        // 別コンテナを増やさずに、空き探索ループなしで Acquire/Release を常に O(1) で完結させる設計。
        slots_.resize(capacity);
        for (size_t i = 0; i < capacity; ++i) {
            slots_[i].nextFree = static_cast<uint32_t>(i + 1);
            slots_[i].generation = 1;
            slots_[i].active = false;

            // 初期プリウォーム数のみ先行生成（デフォルト0で全枠の初回一括生成によるロードフリーズを防止）
            if (i < initialPrewarm) {
                if (factory_) {
                    slots_[i].data = factory_();
                } else {
                    slots_[i].data = std::make_shared<T>();
                }
            } else {
                slots_[i].data = nullptr;
            }
        }
        // 末尾スロットの nextFree に終端マークを設定し、フリーリスト先頭を 0
        // 番にする（capacity==0時は無効インデックス）
        if (capacity > 0) {
            slots_[capacity - 1].nextFree = kInvalidIndex;
        }
        headFree_ = (capacity > 0) ? 0 : kInvalidIndex;
        freeCount_ = capacity;
    }

    /// @brief デストラクタ
    ~ObjectPool() = default;

    /**
     * @brief 未生成のスロットを指定個数だけ先行生成（時分割プリウォーム用）
     * @param count 今回生成する最大個数
     * @return 実際に生成した個数
     */
    size_t Prewarm(size_t count) {
        size_t generated = 0;
        for (auto& slot : slots_) {
            if (generated >= count) {
                break;
            }
            if (!slot.data) {
                if (factory_) {
                    slot.data = factory_();
                } else {
                    slot.data = std::make_shared<T>();
                }
                ++generated;
            }
        }
        return generated;
    }

    /**
     * @brief オブジェクトを O(1) で取得する（未生成スロットの場合はオンデマンドで初回実体化）
     * @return 取得したオブジェクトの Handle。空きがない場合は無効な Handle を返す。
     */
    Handle Acquire() {
        if (headFree_ == kInvalidIndex) {
            return Handle(); // プール満杯（空きなし）
        }

        // フリーリストの先頭（headFree_）を即座に取り出し、先頭ポインタを次の空き番号へ進める（探索ゼロ・O(1)）
        uint32_t index = headFree_;
        headFree_ = slots_[index].nextFree;

        // オンデマンド遅延生成: 未生成スロットの初回利用時のみ実体を構築（2回目以降はそのまま再利用）
        if (!slots_[index].data) {
            if (factory_) {
                slots_[index].data = factory_();
            } else {
                slots_[index].data = std::make_shared<T>();
            }
        }

        slots_[index].active = true;
        --freeCount_;

        // スロット番号と現在の世代を詰めた Handle を発行（古い参照との区別に使用）
        Handle h;
        h.index = index;
        h.generation = slots_[index].generation;

#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
        h.debugPtr = slots_[index].data.get();
#endif
        return h;
    }

    /**
     * @brief オブジェクトを O(1) で返却し、世代を進行させる
     * @param handle 返却するオブジェクトのハンドル
     */
    void Release(Handle handle) {
        if (!IsValidHandle(handle)) {
            return; // 二重返却や古い世代のハンドルを安全に無視
        }

        uint32_t index = handle.index;
        slots_[index].active = false;
        // 世代を進めることで、返却前の古い Handle を使った再利用先オブジェクトへの誤操作を構造的に防止
        slots_[index].generation++;

        // 返却スロットをフリーリストの先頭へ繋ぎ直す（O(1)）
        slots_[index].nextFree = headFree_;
        headFree_ = index;
        ++freeCount_;
    }

    /**
     * @brief ハンドルから実体を取得する
     * @param handle アクセスするハンドル
     * @return 正常なハンドルであれば実体、不正なら初期値またはnullptr
     */
    const std::shared_ptr<T>& Resolve(Handle handle) const {
        static const std::shared_ptr<T> nullPtr = nullptr;
        if (!IsValidHandle(handle)) {
            return nullPtr;
        }
        return slots_[handle.index].data;
    }

    /**
     * @brief FreeCount を取得する。
     * @return 取得された FreeCount
     */
    size_t GetFreeCount() const {
        return freeCount_;
    }
    /**
     * @brief Capacity を取得する。
     * @return 取得された Capacity
     */
    size_t GetCapacity() const {
        return slots_.size();
    }

    /**
     * @brief プール内の全要素に対して処理を実行する（クリーンアップ・破棄時処理用）
     * @param func 各要素に対して呼び出される関数オブジェクト
     */
    void ForEach(const std::function<void(const std::shared_ptr<T>&)>& func) {
        if (!func) {
            return;
        }
        for (auto& slot : slots_) {
            if (slot.data) {
                func(slot.data);
            }
        }
    }

private:
    /**
     * @brief IsValidHandle かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsValidHandle(Handle handle) const {
        if (handle.index >= slots_.size()) {
            return false; // 範囲外インデックス
        }
        if (!slots_[handle.index].active) {
            return false; // 既に返却済み（非アクティブ）
        }
        if (slots_[handle.index].generation != handle.generation) {
            return false; // 世代アンマッチ（再利用前の古いハンドルによる不正アクセスを遮断）
        }
        return true;
    }

    /**
     * @struct Slot
     * @brief プール内のオブジェクト実体・世代番号・使用状態を管理するスロット構造体
     */
    struct Slot {
        std::shared_ptr<T>
            data; ///< オブジェクトの実体（既存のFactoryと互換性を持たせるためshared_ptrを採用。アロケーションは起動時のみ）
        uint32_t nextFree;   ///< 次の空きスロットインデックス（Intrusive Free List用）
        uint32_t generation; ///< 現在の世代
        bool active;         ///< 使用中フラグ
    };

    std::vector<Slot> slots_;
    uint32_t headFree_ = kInvalidIndex;           ///< フリーリストの先頭インデックス
    size_t freeCount_ = 0;                        ///< 空きスロット数
    std::function<std::shared_ptr<T>()> factory_; ///< 遅延生成用ファクトリ関数
};

} // namespace Irufemi
