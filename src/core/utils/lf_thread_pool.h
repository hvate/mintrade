/*
 * 2026 Hvate
 * All rights reserved.
 *
 * lf_thread_pool — 有界阻塞任务队列加 leader/follower 工作线程的线程池，用法和约束见类注释。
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
#include <utility>
#include <boost/circular_buffer.hpp>

namespace ploutus
{
    namespace utils
    {
        /*
         * 单池工作线程：mutex + container_monitor 有界阻塞队列（非 lock-free；类名 lf 为历史遗留）。
         *
         * 任务队列 task_：boost::circular_buffer 容量 128，notify_task 从尾部入队、worker 从头部取 → FIFO。
         * 满时 notify_task 阻塞（try_notify_task 不阻塞、返回 false），空时 worker wait() 阻塞（见 container_monitor.h）。
         *
         * leader/follower：join()/promote() + has_lead_ 保证同一时刻只有一个 worker 在「取任务」；
         * 取到后先 promote 再 handle_task，所以多个 worker 的 handle_task 会并发执行。
         * 只有单线程池才保证任务按入队顺序执行；要求同一 key（如合约）有序时用 dist_thread_pool 按 key 分发。
         *
         * kill()：向 task_ 投递 THREAD_KILL，阻塞至目标线程在 killed_（容量 1）回传 id 后 join 并移除。
         * kill_all()：循环 kill 直至 threads_ 为空；若 kill 无进展则 break（防御性退出）。
         * 析构函数不自动 kill_all；派生类须在 ~Derived 中显式 kill_all()（见 tests/core/lf_test.cpp）。
         *
         * 选用：任务之间无顺序要求、可并发 handle_task → lf_thread_pool。
         * 同一 key 的任务须按顺序处理（如同一合约的行情）→ dist_thread_pool::notify_task(key, task)。
         */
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

                /* 投递任务，队列满时阻塞到有空位。 */
                void notify_task(task_T task)
                {
                    task_.push_back(task_t{ TASK_USER, std::move(task) });
                }

                /*
                 * 不阻塞地投递：队列满时返回 false，task 原样留给调用方（可改用 notify_task 阻塞投递）。
                 * @param task 要投递的任务，投递成功时被移走
                 * @return 投递成功为 true
                 */
                bool try_notify_task(task_T& task)
                {
                    task_t t{ TASK_USER, std::move(task) };
                    if (task_.try_push_back(std::move(t))) return true;

                    task = std::move(t.user_);
                    return false;
                }

                void kill()
                {
                    if (threads_.empty()) return;

                    // THREAD_KILL 插到队头，让某个 worker 尽快退出。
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

                /*
                 * 起一个 worker；起线程失败时抛 std::system_error。
                 * @param cpus 要绑的核，nullptr 不绑
                 * @return 绑核结果：0 成功或没要求绑核，否则是 pthread_setaffinity_np 的错误码（线程照常运行）
                 */
                int spawn(cpu_set_t* cpus = nullptr)
                {
                    threads_.push_back(std::shared_ptr<std::thread>(new std::thread(&lf_thread_pool::tfunc, this)));
                    if (!cpus) return 0;

                    return pthread_setaffinity_np(threads_.back()->native_handle(), sizeof(*cpus), cpus);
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
                            handle_task(std::move(t.user_));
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
                container_monitor<boost::circular_buffer<task_t>> task_;       // 有界 128，阻塞 + FIFO
                container_monitor<boost::circular_buffer<std::thread::id>> killed_; // kill 握手，容量 1
                std::vector<std::shared_ptr<std::thread>> threads_;
        };
    }
}

#endif
