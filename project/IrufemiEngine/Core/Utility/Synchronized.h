#pragma once
#include <shared_mutex>
#include <mutex>
#include <utility>
#include <type_traits>

namespace Irufemi {

namespace Detail {
/**
 * @struct IsSharedMutex
 * @brief 指定されたミューテックス型が lock_shared() をサポートするか判定する型特性
 */
template <typename M, typename = void> struct IsSharedMutex : std::false_type {};

template <typename M>
struct IsSharedMutex<
    M, std::void_t<decltype(std::declval<M>().lock_shared()), decltype(std::declval<M>().unlock_shared())>>
    : std::true_type {};

template <typename M>
using SharedOrUniqueLock = std::conditional_t<IsSharedMutex<M>::value, std::shared_lock<M>, std::unique_lock<M>>;
} // namespace Detail

/**
 * @class Synchronized
 * @brief データとその保護用ミューテックスを一体化し、スレッド安全なアクセスを強制するRAIIモニタ型ラッパー
 * @details 内部データへのアクセスには必ず ReadLock または WriteLock の取得を要するため、
 *          マルチスレッド環境におけるロックの取得忘れやデータ競合をコンパイルレベルで根絶します。
 *          MutexType が lock_shared を持つ場合は共有ロック（shared_lock）、通常の mutex の場合は unique_lock
 * に自動でフォールバックします。
 * @tparam T スレッドセーフに保護する対象のデータ型
 * @tparam MutexType 使用するミューテックス型（デフォルト: std::shared_mutex）
 */
template <typename T, typename MutexType = std::shared_mutex> class Synchronized {
public:
    /**
     * @class ReadGuard
     * @brief 読み取り専用アクセスを提供するRAII共有ロックガード（Proxy）
     * @warning Get() / operator* で取得した参照をこのガードの生存期間外へ保持しないでください（Use-Outside-Lock
     * 防止）。 原則として WithRead() の使用を推奨します。
     */
    class ReadGuard {
    public:
        /// @brief コンストラクタ（共有ロックを取得する）
        ReadGuard(const T& data, MutexType& mutex) : data_(data), lock_(mutex) {}

        /// @brief 保護されたデータへの読み取り専用アクセス演算子およびゲッター
        const T* operator->() const noexcept {
            return &data_;
        }
        const T& operator*() const noexcept {
            return data_;
        }
        const T& Get() const noexcept {
            return data_;
        }

    private:
        const T& data_;
        Detail::SharedOrUniqueLock<MutexType> lock_;
    };

    /**
     * @class WriteGuard
     * @brief 読み書きアクセスを提供するRAII排他ロックガード（Proxy）
     * @warning Get() / operator* で取得した参照をこのガードの生存期間外へ保持しないでください（Use-Outside-Lock
     * 防止）。 原則として WithWrite() の使用を推奨します。
     */
    class WriteGuard {
    public:
        /// @brief コンストラクタ（排他ロックを取得する）
        WriteGuard(T& data, MutexType& mutex) : data_(data), lock_(mutex) {}

        /// @brief 保護されたデータへの読み書きアクセス演算子およびゲッター
        T* operator->() noexcept {
            return &data_;
        }
        T& operator*() noexcept {
            return data_;
        }
        T& Get() noexcept {
            return data_;
        }

    private:
        T& data_;
        std::unique_lock<MutexType> lock_;
    };

    /// @brief コンストラクタ群（デフォルト・コピー・ムーブ・直接構築）およびデストラクタ
    Synchronized() = default;
    explicit Synchronized(const T& initialValue) : data_(initialValue) {}
    explicit Synchronized(T&& initialValue) : data_(std::move(initialValue)) {}

    template <typename... Args> explicit Synchronized(Args&&... args) : data_(std::forward<Args>(args)...) {}

    ~Synchronized() = default;

    Synchronized(const Synchronized&) = delete;
    Synchronized& operator=(const Synchronized&) = delete;
    Synchronized(Synchronized&&) = delete;
    Synchronized& operator=(Synchronized&&) = delete;

    /**
     * @brief 読み取り専用アクセス用ガードを取得（共有ロック）
     * @warning 取得したガードより長い生存期間で内部参照を保持しないでください。通常は WithRead() の利用を推奨します。
     * @return 読み取り専用RAIIガード
     */
    [[nodiscard]] ReadGuard Read() const {
        return ReadGuard(data_, mutex_);
    }

    /**
     * @brief 読み書きアクセス用ガードを取得（排他ロック）
     * @warning 取得したガードより長い生存期間で内部参照を保持しないでください。通常は WithWrite() の利用を推奨します。
     * @return 読み書き用RAIIガード
     */
    [[nodiscard]] WriteGuard Write() {
        return WriteGuard(data_, mutex_);
    }

    /**
     * @brief 共有ロックを取得してラムダ式を実行（関数型スコープアクセス）
     * @tparam Func 実行する関数・ラムダ式
     * @param func 読み取り専用データ参照を受け取る関数
     * @return 関数の戻り値
     */
    template <typename Func> auto WithRead(Func&& func) const -> decltype(func(std::declval<const T&>())) {
        Detail::SharedOrUniqueLock<MutexType> lock(mutex_);
        return func(data_);
    }

    /**
     * @brief 排他ロックを取得してラムダ式を実行（関数型スコープアクセス）
     * @tparam Func 実行する関数・ラムダ式
     * @param func 変更可能データ参照を受け取る関数
     * @return 関数の戻り値
     */
    template <typename Func> auto WithWrite(Func&& func) -> decltype(func(std::declval<T&>())) {
        std::unique_lock<MutexType> lock(mutex_);
        return func(data_);
    }

private:
    T data_{};
    mutable MutexType mutex_;
};

} // namespace Irufemi
