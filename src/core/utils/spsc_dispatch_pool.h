/*
 * 2026 Hvate
 * All rights reserved.
 *
 * spsc_dispatch_pool — 按 key 把任务分给固定的分发线程，每个分发线程一条 SPSC 无锁队列（thirdparty/spsc/spsc_new.h）。
 */
#ifndef __PLOUTUS_UTILS_SPSC_DISPATCH_POOL_H__
#define __PLOUTUS_UTILS_SPSC_DISPATCH_POOL_H__

#include "spsc_new.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#include <pthread.h>
#include <sched.h>

namespace ploutus
{
    namespace utils
    {
        /*
         * 按 key 把任务分给固定的分发线程，同一 key 的任务在同一线程上按投递顺序执行。
         *
         * 每个分发线程一条有界 SPSC 无锁队列，所以同一时刻只能有一个线程投递（行情：柜台回调线程）。
         * 分发线程只在 start 里一次起齐，stop 之后不再起。派生类实现 handle_task，并且必须在自己析构之前调 stop，
         * 否则分发线程可能调到已经析构的 handle_task。
         *
         * 分发线程没活时怎么等，由 start 的 spin_us 定：
         *   - 小于 0：一直忙等，交接最快，一个线程占满一个核，只在独占的隔离核上用；
         *   - 等于 0：队列一空就睡，投递方发现它在睡才去叫醒，不占 CPU；
         *   - 大于 0：先忙等这么多微秒，还没活再睡。
         *
         * @tparam task_T   任务类型：要可平凡复制（队列按字节搬运）、可默认构造
         * @tparam Capacity 每个分发线程的队列容量，2 的幂
         */
        template <typename task_T, size_t Capacity>
        class spsc_dispatch_pool
        {
            public:
                spsc_dispatch_pool() = default;
                spsc_dispatch_pool(const spsc_dispatch_pool&) = delete;
                spsc_dispatch_pool& operator = (const spsc_dispatch_pool&) = delete;

                virtual ~spsc_dispatch_pool()
                {
                    stop();
                }

                /* 字符串 key（如合约代码）→ 分发用哈希。 */
                static size_t key_of(std::string_view key)
                {
                    return std::hash<std::string_view>{}(key);
                }

                /*
                 * 起分发线程。只调一次，在第一次投递之前；起线程失败时先收掉已起的，再抛 std::system_error。
                 * @param workers 分发线程数，0 当 1
                 * @param cpus    分发线程绑的核，nullptr 不绑
                 * @param spin_us 没活时先忙等多少微秒再睡；小于 0 一直忙等
                 * @return 绑核结果：0 成功或没要求绑核，否则是 pthread_setaffinity_np 的错误码（线程照常运行）
                 */
                int start(size_t workers, const cpu_set_t* cpus, int64_t spin_us)
                {
                    spin_us_ = spin_us;
                    std::vector<std::unique_ptr<worker_t>> started;
                    int pin_error = 0;
                    try
                    {
                        for (size_t i = 0; i < (workers > 0 ? workers : 1); ++i)
                        {
                            auto worker = std::make_unique<worker_t>();
                            worker->thread = std::thread(&spsc_dispatch_pool::run, this, worker.get());
                            started.push_back(std::move(worker));
                            if (!cpus) continue;

                            const int rc = pthread_setaffinity_np(started.back()->thread.native_handle(), sizeof(*cpus), cpus);
                            if (rc != 0) pin_error = rc;
                        }
                    }
                    catch (...)
                    {
                        stop_workers(started);
                        throw;
                    }

                    workers_ = std::move(started);
                    count_.store(workers_.size(), std::memory_order_release);
                    return pin_error;
                }

                /*
                 * 不阻塞地投递，只能在投递线程上调。没起线程或已经 stop 时直接丢弃。
                 * @param key  分发 key，同一 key 进同一个分发线程
                 * @param task 要投递的任务，按字节拷进队列
                 * @return 那个分发线程的队列满了为 false（任务没进队列），否则为 true
                 */
                bool try_post(size_t key, const task_T& task)
                {
                    const size_t count = count_.load(std::memory_order_acquire);
                    if (count == 0) return true;

                    worker_t& worker = *workers_[key % count];
                    if (!worker.queue->push(task)) return false;

                    wake_if_sleeping(worker);
                    return true;
                }

                /*
                 * 投递，那个分发线程的队列满了就等到有空位（先忙等，等久了让出 CPU），不丢任务。只能在投递线程上调。
                 * @param key  分发 key，同一 key 进同一个分发线程
                 * @param task 要投递的任务，按字节拷进队列
                 */
                void post(size_t key, const task_T& task)
                {
                    for (unsigned spins = 0; !try_post(key, task); ++spins)
                    {
                        if (spins < kSpinsBeforeSleep) cpu_relax();
                        else std::this_thread::sleep_for(std::chrono::microseconds(50));
                    }
                }

                /* 停掉所有分发线程并等它们退出，队列里还没处理的任务丢弃。幂等；不得在分发线程上调，调时不能再有人投递。 */
                void stop()
                {
                    count_.store(0, std::memory_order_release);
                    stop_workers(workers_);
                    workers_.clear();
                }

                /* 在跑的分发线程数；stop 之后为 0。 */
                size_t size() const
                {
                    return count_.load(std::memory_order_acquire);
                }

                /* 分发线程上处理一个任务。不得抛异常：分发线程上没人接，漏出去进程 terminate。 */
                virtual void handle_task(task_T& task) = 0;

            private:
                typedef SPSCQueue<task_T, Capacity> queue_t;

                static constexpr unsigned kSpinsBeforeSleep = 4096;   // post 等空位时先忙等这么多轮，再改成每轮睡 50 微秒

                /* 一个分发线程。sleeping 投递方每条都读、分发线程只在睡前睡后写，单独占一条缓存行 */
                struct worker_t
                {
                    worker_t()
                      : queue(new queue_t)
                    {
                        queue->prefault();
                    }

                    std::unique_ptr<queue_t> queue;                    // 投递线程 push、分发线程 pop
                    std::thread thread;                                // 分发线程
                    alignas(64) std::atomic<bool> sleeping{ false };   // 分发线程睡下前置 true、醒来置 false
                    alignas(64) std::atomic<bool> stopping{ false };   // stop 置 true，分发线程看到就退出
                    std::mutex mutex;                                  // 只在睡下、叫醒时用
                    std::condition_variable cv;                        // 叫醒睡着的分发线程
                };

                static void cpu_relax()
                {
#if defined(__x86_64__) || defined(__i386__)
                    __builtin_ia32_pause();
#else
                    std::this_thread::yield();
#endif
                }

                static void stop_workers(std::vector<std::unique_ptr<worker_t>>& workers)
                {
                    for (auto& worker : workers)
                    {
                        worker->stopping.store(true, std::memory_order_release);
                        std::lock_guard<std::mutex> lock(worker->mutex);
                        worker->cv.notify_one();
                    }

                    for (auto& worker : workers)
                    {
                        if (worker->thread.joinable()) worker->thread.join();
                    }
                }

                void run(worker_t* worker)
                {
                    task_T task{};
                    while (!worker->stopping.load(std::memory_order_relaxed))
                    {
                        if (worker->queue->pop(task) || wait_for_task(*worker, task)) handle_task(task);
                    }
                }

                /* 队列空了：按 spin_us_ 先忙等，还没活就睡。拿到任务返回 true，要停了返回 false */
                bool wait_for_task(worker_t& worker, task_T& task)
                {
                    if (spin_us_ < 0)
                    {
                        while (!worker.stopping.load(std::memory_order_relaxed))
                        {
                            if (worker.queue->pop(task)) return true;
                        }
                        return false;
                    }

                    if (spin_us_ > 0)
                    {
                        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(spin_us_);
                        do
                        {
                            for (int i = 0; i < 64; ++i)
                            {
                                if (worker.queue->pop(task)) return true;
                            }
                        } while (std::chrono::steady_clock::now() < until && !worker.stopping.load(std::memory_order_relaxed));
                    }

                    // 先挂「在睡」再看一眼队列；投递方是先入队再看「在睡」。两边中间各隔一道全屏障，
                    // 要么这里看到新任务，要么投递方看到「在睡」来叫醒，不会两边都错过
                    worker.sleeping.store(true, std::memory_order_relaxed);
                    std::atomic_thread_fence(std::memory_order_seq_cst);
                    bool got = worker.queue->pop(task);
                    if (!got)
                    {
                        std::unique_lock<std::mutex> lock(worker.mutex);
                        worker.cv.wait(lock, [&] { return (got = worker.queue->pop(task)) || worker.stopping.load(std::memory_order_relaxed); });
                    }
                    worker.sleeping.store(false, std::memory_order_relaxed);
                    return got;
                }

                /* 投递后调：分发线程在睡就叫醒。一直忙等的分发线程不会睡，连屏障都省掉 */
                void wake_if_sleeping(worker_t& worker)
                {
                    if (spin_us_ < 0) return;

                    std::atomic_thread_fence(std::memory_order_seq_cst);
                    if (!worker.sleeping.load(std::memory_order_relaxed)) return;

                    std::lock_guard<std::mutex> lock(worker.mutex);
                    worker.cv.notify_one();
                }

            private:
                int64_t spin_us_ = 0;                             // 见 start；起线程前定好，之后只读
                std::atomic<size_t> count_{ 0 };                  // 在跑的分发线程数；投递方据此选线程，0 表示丢弃
                std::vector<std::unique_ptr<worker_t>> workers_;  // start 里一次起齐，stop 里清空
        };
    }
}

#endif
