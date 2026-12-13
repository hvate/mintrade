/*
 * 2026 Hvate
 * All rights reserved.
 *
 * dist_thread_pool — 本头文件类型与接口声明。
 */
 
#ifndef __PLOUTUS_UTILS_DIST_THREAD_POOL_T__
#define __PLOUTUS_UTILS_DIST_THREAD_POOL_T__

#include "lf_thread_pool.h"

#include <memory>
#include <vector>
#include <atomic>
#include <cassert>
#include <thread>
#include <shared_mutex>
#include <string_view>
#include <functional>
#include <utility>

namespace ploutus
{
    namespace utils
    {
        /**
         * 行情工作线程数：requested > 0 按指定值；0 表示按 CPU 核数（hardware_concurrency，取不到时为 1）。
         * 行情按合约哈希固定到某个线程，策略逻辑也在这些线程上跑，线程数远超核数只会多切换、不会更快。
         */
        inline size_t resolve_worker_count(size_t requested)
        {
            if (requested > 0) return requested;
            const unsigned cores = std::thread::hardware_concurrency();
            return cores > 0 ? cores : 1;
        }

        // 多个单线程 lf_thread_pool 子池，每个子池 FIFO、有界阻塞（见 lf_thread_pool.h）。
        // notify_task(key, task)：按 key 固定子池，同一 key 的任务在同一线程上按入队顺序执行。
        //   行情等有顺序要求的任务必须用这个（key 取合约哈希，见 key_of）。
        // notify_task(task)：round-robin 选子池，不保证任务之间的顺序，只用于互相独立的任务。
        // try_notify_task(key, task)：同 notify_task(key, task)，但子池队列满时不阻塞、返回 false。
        // kill/kill_all/spawn/start_all 在 shared_timed_mutex 下操作 threads_ 向量。
        template <typename task_T>
        class dist_thread_pool
        {
            private:
                class thread_t : public lf_thread_pool<task_T>
                {
                    public:
                        thread_t(dist_thread_pool* pool) 
                          : pool_(pool)
                        {
                        }

                        virtual void handle_task(task_T t) final
                        {
                            pool_->handle_task(std::move(t));
                        }

                    private:
                        dist_thread_pool* pool_;
                };

            public:
                dist_thread_pool() 
                  : cur_thread_{0}, threads_{}
                {
                }

                /** 字符串 key（如合约代码）→ 分发用哈希。 */
                static size_t key_of(std::string_view key)
                {
                    return std::hash<std::string_view>{}(key);
                }

                void notify_task(size_t key, task_T task)
                {
                    std::shared_lock<std::shared_timed_mutex> lock(mutex_);
                    assert(threads_.size());
                    threads_[key % threads_.size()]->notify_task(std::move(task));
                }

                /**
                 * 按 key 不阻塞地投递：那个子池的队列满了返回 false，task 原样留给调用方。
                 * @param key 分发 key（同 notify_task）
                 * @param task 要投递的任务，投递成功时被移走
                 * @return 投递成功为 true
                 */
                bool try_notify_task(size_t key, task_T& task)
                {
                    std::shared_lock<std::shared_timed_mutex> lock(mutex_);
                    assert(threads_.size());
                    return threads_[key % threads_.size()]->try_notify_task(task);
                }

                void notify_task(task_T task)
                {
                    std::shared_lock<std::shared_timed_mutex> lock(mutex_);
                    assert(threads_.size());
                    auto i = (++cur_thread_) % threads_.size();
                    threads_[i]->notify_task(std::move(task));
                }

                void kill()
                {
                    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
                    threads_.back()->kill_all();
                    threads_.pop_back();
                }

                void start_all(size_t n)
                {
                    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
                    for (size_t i = 0; i < n; ++i)
                    {
                        auto thread = std::shared_ptr<thread_t>(new thread_t(this));
                        thread->spawn();
                        threads_.push_back(thread);
                    }
                }

                /**
                 * 加一个单线程子池；起线程失败时抛 std::system_error。
                 * @param cpus 要绑的核，nullptr 不绑
                 * @return 绑核结果：0 成功或没要求绑核，否则是 pthread_setaffinity_np 的错误码（线程照常运行）
                 */
                int spawn(cpu_set_t* cpus = nullptr)
                {
                    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
                    auto thread = std::shared_ptr<thread_t>(new thread_t(this));
                    const int rc = thread->spawn(cpus);
                    threads_.push_back(thread);
                    return rc;
                }

                void kill_all()
                {
                    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
                    for (auto& thread: threads_)
                    {
                        thread->kill_all();
                    }

                    threads_.clear();
                }

                virtual ~dist_thread_pool() { kill_all(); }
                virtual void handle_task(task_T t) = 0;

            private:
                std::shared_timed_mutex mutex_;
                std::atomic<size_t> cur_thread_;
                std::vector<std::shared_ptr<thread_t>> threads_;
        };
    }
}

#endif
