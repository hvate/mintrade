/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_UTILS_DIST_THREAD_POOL_T__
#define __PLOUTUS_UTILS_DIST_THREAD_POOL_T__

#include "lf_thread_pool.h"
#include <mutex>
#include <shared_mutex>
#include <memory>
#include <vector>
#include <cassert>
#include <atomic>

namespace ploutus
{
    namespace utils
    {
        template <typename task_T>
        class dist_thread_pool
        {
            private:
                class thread_t: public lf_thread_pool<task_T>
                {
                    public:
                        thread_t(dist_thread_pool * pool):
                            pool_(pool)
                        {
                            assert(pool);
                        }
                        virtual void handle_task(task_T t) final
                        {
                            pool_->handle_task(t);
                        }
                    private:
                        dist_thread_pool * pool_;
                };
            public:
                dist_thread_pool(): threads_{}
                {
                }

                void notify_task(task_T task)
                {
                    std::shared_lock<std::shared_timed_mutex> lock(m_);
                    assert(threads_.size());
                    auto i = (++cur_thread_) % threads_.size();
                    threads_[i]->notify_task(task);
                }

                void kill()
                {
                    std::unique_lock<std::shared_timed_mutex> lock(m_);
                    threads_.back()->kill_all();
                    threads_.pop_back();
                }
                void start_all(size_t n)
                {
                    std::unique_lock<std::shared_timed_mutex> lock(m_);
                    for (size_t i = 0; i < n; ++i)
                    {
                        auto thread = std::shared_ptr<thread_t>(new thread_t(this));
                        thread->spawn();
                        threads_.push_back(thread);
                    }
                }
                void spawn(cpu_set_t * cpus = nullptr)
                {
                    std::unique_lock<std::shared_timed_mutex> lock(m_);
                    auto thread = std::shared_ptr<thread_t>(new thread_t(this));
                    thread->spawn(cpus);
                    threads_.push_back(thread);
                }
                void kill_all()
                {
                    std::unique_lock<std::shared_timed_mutex> lock(m_);
                    for (auto & thread: threads_)
                    {
                        thread->kill_all();
                    }
                    threads_.clear();
                }
            virtual ~dist_thread_pool() { }
            virtual void handle_task(task_T t) = 0;
        private:
            std::shared_timed_mutex m_;
            std::vector<std::shared_ptr<thread_t>> threads_;
            std::atomic<size_t> cur_thread_;
        };

    }
}

#endif
