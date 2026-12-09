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
#include <shared_mutex>

namespace ploutus
{
    namespace utils
    {
        // 多 lf_thread_pool 分发：notify_task 按 atomic cur_thread_ round-robin 选一个子池入队；
        // 各子池内部仍为 LIFO、有界阻塞、单线程 handle_task（见 lf_thread_pool.h）。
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
                            pool_->handle_task(t);
                        }

                    private:
                        dist_thread_pool* pool_;
                };

            public:
                dist_thread_pool() 
                  : cur_thread_{0}, threads_{}
                {
                }

                void notify_task(task_T task)
                {
                    std::shared_lock<std::shared_timed_mutex> lock(mutex_);
                    assert(threads_.size());
                    auto i = (++cur_thread_) % threads_.size();
                    threads_[i]->notify_task(task);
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

                void spawn(cpu_set_t* cpus = nullptr)
                {
                    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
                    auto thread = std::shared_ptr<thread_t>(new thread_t(this));
                    thread->spawn(cpus);
                    threads_.push_back(thread);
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
