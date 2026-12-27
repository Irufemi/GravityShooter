#pragma once

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <future>
#include <atomic>
#include <stdexcept>
#include <tuple>
#include "Core/System/TaskGroup.h"

namespace Irufemi {

/**
 * @class ThreadPool
 * @brief 複数のワーカースレッドを用いてタスクを並列実行するクラス
 */
class ThreadPool {
public:
    /**
     * @brief スレッドプールの初期化
     * @param numThreads 生成するスレッド数
     */
    explicit ThreadPool(size_t numThreads);

    /**
     * @brief デストラクタ（全スレッドの終了を待機）
     */
    ~ThreadPool();

    /**
     * @brief タスクをキューに追加し、戻り値を追跡するための future を返す
     * @tparam F 関数型
     * @tparam Args 引数型
     * @param f 実行する関数
     * @param args 関数の引数
     * @return 実行結果を取得するための std::future
     */
    template <class F, class... Args>
    auto Enqueue(F&& f, Args&&... args) -> std::future<typename std::invoke_result_t<F, Args...>>;

    /**
     * @brief タスクを特定の TaskGroup に紐付けてキューに追加し、future を返す
     */
    template <class F, class... Args>
    auto Enqueue(std::shared_ptr<TaskGroup> group, F&& f, Args&&... args)
        -> std::future<typename std::invoke_result_t<F, Args...>>;

    /**
     * @brief 現在処理中のスレッド数を取得
     */
    size_t GetActiveThreadCount() const {
        return activeThreads_.load();
    }

    /**
     * @brief キューで待機中のタスク数を取得
     */
    size_t GetQueuedTaskCount() const {
        std::lock_guard<std::mutex> lock(queueMutex_);
        return tasks_.size();
    }

    /**
     * @brief 前回の取得から完了したタスクの数を取得し、内部カウンターをリセットする
     */
    size_t PopCompletedTaskCount() {
        return completedTasks_.exchange(0);
    }

    /**
     * @brief スレッドプールの全体のスレッド数を取得
     */
    size_t GetTotalThreadCount() const {
        return workers_.size();
    }

private:
    // ワーカースレッドの配列
    std::vector<std::thread> workers_;
    // タスクキュー
    std::queue<std::function<void()>> tasks_;

    // 同期用
    // NOTE: std::condition_variable::wait に渡す std::unique_lock<std::mutex> が
    // 言語仕様上必須のため、Synchronized<T> ではなく生の std::mutex を意図して維持しています。
    mutable std::mutex queueMutex_;
    std::condition_variable condition_;
    std::atomic<bool> stop_;

    // 監視用メトリクス
    std::atomic<size_t> activeThreads_{0};
    std::atomic<size_t> completedTasks_{0};
};

inline ThreadPool::ThreadPool(size_t numThreads) : stop_(false) {
    // 並列 Update / 非同期 Raycast / 非同期ボクセル化を支える常駐ワーカースレッド群を起動。
    // タスク未到着時は condition_variable でスリープし、CPU ビジーウェイトを発生させない。
    for (size_t i = 0; i < numThreads; ++i) {
        workers_.emplace_back([this] {
            while (true) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(this->queueMutex_);
                    this->condition_.wait(lock, [this] { return this->stop_ || !this->tasks_.empty(); });
                    if (this->stop_ && this->tasks_.empty()) {
                        return;
                    }
                    task = std::move(this->tasks_.front());
                    this->tasks_.pop();
                }

                ++this->activeThreads_;
                task();
                --this->activeThreads_;
                ++this->completedTasks_;
            }
        });
    }
}

template <class F, class... Args>
auto ThreadPool::Enqueue(F&& f, Args&&... args) -> std::future<typename std::invoke_result_t<F, Args...>> {
    using return_type = typename std::invoke_result_t<F, Args...>;

    // 任意の戻り値型・引数を packaged_task に包み、呼び出し元へ std::future で非同期結果を受け渡す
    auto task = std::make_shared<std::packaged_task<return_type()>>(
        [func = std::forward<F>(f), argsTuple = std::make_tuple(std::forward<Args>(args)...)]() mutable -> return_type {
            return std::apply(std::move(func), std::move(argsTuple));
        });

    std::future<return_type> res = task->get_future();
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        if (stop_) {
            throw std::runtime_error("Enqueue on stopped ThreadPool");
        }
        tasks_.emplace([task]() { (*task)(); });
    }
    condition_.notify_one();
    return res;
}

template <class F, class... Args>
auto ThreadPool::Enqueue(std::shared_ptr<TaskGroup> group, F&& f, Args&&... args)
    -> std::future<typename std::invoke_result_t<F, Args...>> {
    if (group) {
        group->NotifyTaskStarted();
    }

    // RAII スコープガードをラムダに所有させ、正常完了・例外送出・~ThreadPool() による未実行破棄の
    // いずれの経路でも確実に NotifyTaskFinished() が呼ばれるようにする（TaskGroup::Wait() デッドロック防止）
    struct TaskGroupScopeGuard {
        std::shared_ptr<TaskGroup> grp;
        ~TaskGroupScopeGuard() {
            if (grp) {
                grp->NotifyTaskFinished();
            }
        }
    };
    auto guard = std::make_shared<TaskGroupScopeGuard>(TaskGroupScopeGuard{std::move(group)});

    using return_type = typename std::invoke_result_t<F, Args...>;
    auto task = std::make_shared<std::packaged_task<return_type()>>(
        [func = std::forward<F>(f), argsTuple = std::make_tuple(std::forward<Args>(args)...)]() mutable -> return_type {
            return std::apply(std::move(func), std::move(argsTuple));
        });

    std::future<return_type> res = task->get_future();
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        if (stop_) {
            throw std::runtime_error("Enqueue on stopped ThreadPool");
        }

        tasks_.emplace([task, guard = std::move(guard)]() { (*task)(); });
    }
    condition_.notify_one();
    return res;
}

inline ThreadPool::~ThreadPool() {
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        stop_ = true;
        // アプリケーション終了時など、未実行のタスクを破棄して速やかにスレッドを終了させる
        std::queue<std::function<void()>> emptyQueue;
        std::swap(tasks_, emptyQueue);
    }
    condition_.notify_all();
    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

} // namespace Irufemi
