/*
 * 2026 Hvate
 * All rights reserved.
 *
 * lf_thread_pool — 本头文件类型与接口声明。
 */
#ifndef __PLOUTUS_UTILS_LF_THREAD_POOL_T__
#define __PLOUTUS_UTILS_LF_THREAD_POOL_T__

#include "container_monitor.h"

#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <sched.h>
#include <algorithm>
#include <cassert>
#include <boost/circular_buffer.hpp>

namespace ploutus
{
    namespace utils
    {
        // 单池工作线程：mutex + container_monitor 有界阻塞队列（非 lock-free；类名 lf 为历史遗留）。
        //
        // 任务队列 task_：boost::circular_buffer 容量 128，push_front/pop_front 同端 → LIFO（栈语义）。
        // 满时 notify_task 阻塞，空时 worker wait() 阻塞（见 container_monitor.h）。
        //
        // 单线程执行：join()/promote() + has_lead_ 保证同一时刻仅一个 worker 在 handle_task；
        // 取任务前 join 等待 lead，处理完 promote 释放 lead 唤醒下一个 worker。
        //
        // kill()：向 task_ 投递 THREAD_KILL，阻塞至目标线程在 killed_（容量 1）回传 id 后 join 并移除。
        // kill_all()：循环 kill 直至 threads_ 为空；若 kill 无进展则 break（防御性退出）。
        // 析构函数不自动 kill_all；派生类须在 ~Derived 中显式 kill_all()（见 tests/core/lf_test.cpp）。
        //
        // 选用：单池、LIFO、同池内串行 handle_task → lf_thread_pool。
        // 多池 round-robin 分发、每池仍 LIFO → dist_thread_pool（如 FTDC md_exchange_imp_t）。
        template <typename task_T>
        class lf_thread_pool
        {
            private:
                enum task_type_t
                {
                    TASK_USER,
                    THREAD_KILL
                };

                struct task_t
                {
                    task_type_t type_;
                    task_T user_;
                };

            public:
                lf_thread_pool(size_t thread_num = 0) 
                  : has_lead_(false), task_(128), killed_(1), threads_(thread_num)
                {
                }

                void notify_task(task_T task)
                {
                    task_t t{ TASK_USER, task };
                    task_.push_front(t);
                }

                void kill()
                {
                    if (threads_.empty())
                    {
                        return;
                    }

                    task_.push_front(task_t{ THREAD_KILL, task_T() });
                    const std::thread::id id = killed_.pop_front();
                    assert(id != std::thread::id{} && "lf_thread_pool::kill: killed_ returned invalid thread id");

                    auto it = std::find_if(threads_.begin(), threads_.end(),
                        [&id](const std::shared_ptr<std::thread>& t) { return id == t->get_id(); });
                    if (it == threads_.end())
                    {
                        assert(false && "lf_thread_pool::kill: thread id not found in threads_");
                        return;
                    }

                    (*it)->join();
                    threads_.erase(it);
                }

                void start_all(size_t n)
                {
                    for (size_t i = 0; i < n; ++i)
                    {
                        spawn();
                    }
                }

                void spawn(cpu_set_t* cpus = nullptr)
                {
                    threads_.push_back(std::shared_ptr<std::thread>(new std::thread(&lf_thread_pool::tfunc, this)));
                    if(cpus)
                    {
                        pthread_setaffinity_np(threads_.back()->native_handle(), sizeof(*cpus), cpus);
                    }
                }

                void kill_all()
                {
                    while (!threads_.empty())
                    {
                        const size_t before = threads_.size();
                        kill();
                        if (threads_.size() == before)
                        {
                            assert(false && "lf_thread_pool::kill_all: kill made no progress");
                            break;
                        }
                    }
                }

                virtual ~lf_thread_pool() 
                {
                    kill_all();
                }
                virtual void handle_task(task_T t) = 0;

            private:
                task_t wait()
                {
                    return task_.pop_front();
                }

                void tfunc()
                {
                    for (;;)
                    {
                        join();
                        task_t t = wait();
                        switch (t.type_)
                        {
                            case THREAD_KILL:
                            {
                                promote();
                                killed_.push_front(std::this_thread::get_id());
                                return;
                            }

                            case TASK_USER:

                            default:
                            promote();
                            handle_task(t.user_);
                            break;
                        }
                    }
                }

                void join()
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    while (has_lead_)
                    {
                        cv_.wait(lock);
                    }
                    has_lead_ = true;
                }

                void promote()
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (has_lead_ == true)
                    {
                        has_lead_ = false;
                        cv_.notify_one();
                    }
                }

            private:
                bool has_lead_;
                std::mutex mutex_;
                std::condition_variable cv_;
                container_monitor<boost::circular_buffer<task_t>> task_;       // 有界 128，阻塞 + LIFO
                container_monitor<boost::circular_buffer<std::thread::id>> killed_; // kill 握手，容量 1
                std::vector<std::shared_ptr<std::thread>> threads_;
        };
    }
}

#endif
