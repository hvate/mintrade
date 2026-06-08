/*
 * 2026 Hvate
 * All rights reserved.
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
#include <boost/circular_buffer.hpp>

namespace ploutus
{
    namespace utils
    {
        // 工作线程池。名称中的 lf 为历史遗留，任务队列实际为 mutex + container_monitor（非 lock-free）。
        // task_：有界 circular_buffer(128)，LIFO 取任务；killed_：线程退出时回传 thread::id 供 join。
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
                task_.push_front(task_t{ THREAD_KILL, task_T() });
                std::thread::id id = killed_.pop_front();
                auto it = std::find_if(threads_.begin(), threads_.end(), [&id](std::shared_ptr<std::thread> t) { return id == t->get_id(); });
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
                while (threads_.size())
                {
                    kill();
                }
            }
            virtual ~lf_thread_pool() { }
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
                            promote();
                            killed_.push_front(std::this_thread::get_id());
                            return;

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
                std::unique_lock<std::mutex> lock(m_);
                while (has_lead_)
                {
                    cv_.wait(lock);
                }
                has_lead_ = true;
            }

            void promote()
            {
                std::unique_lock<std::mutex> lock(m_);
                if (has_lead_ == true)
                {
                    has_lead_ = false;
                    cv_.notify_one();
                }
            }

        private:
            bool has_lead_;
            std::mutex m_;
            std::condition_variable cv_;
            container_monitor<boost::circular_buffer<task_t>> task_;       // 有界 128，阻塞 + LIFO
            container_monitor<boost::circular_buffer<std::thread::id>> killed_; // kill 握手，容量 1
            std::vector<std::shared_ptr<std::thread>> threads_;
        };
    }
}

#endif
