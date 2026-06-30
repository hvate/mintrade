/*
 * 2026 Hvate
 * All rights reserved.
 *
 * container_monitor — 本头文件类型与接口声明。
 */
#ifndef __PLOUTUS_UTILS_CONTAINER_MONITOR_T__
#define __PLOUTUS_UTILS_CONTAINER_MONITOR_T__

#include <mutex>
#include <condition_variable>

namespace ploutus
{
    namespace utils
    {
        // 有界阻塞容器包装：底层须实现 full()/empty()/push_front/front/pop_front（常用 boost::circular_buffer）。
        // push_front 与 pop_front 均从同一端操作 → LIFO（栈），非 FIFO 队列。
        // 满时 push 阻塞于 notfull_c_，空时 pop 阻塞于 notempty_c_。
        // 主要用于 lf_thread_pool 的 task_/killed_ 队列（见 lf_thread_pool.h）。
        template <typename container_T>
        class container_monitor
        {
            public:
                typedef typename container_T::value_type value_type;
                typedef typename container_T::size_type size_type;
                typedef const value_type& param_value_type;

            public:
                template <typename ...arg_Ts>
                container_monitor(arg_Ts... paras) 
                : container_(paras...)
                {
                }

                void push_front(param_value_type v)
                {
                    {
                        std::unique_lock<std::mutex> lock(m_);
                        while (container_.full())
                        {
                            notfull_c_.wait(lock);
                        }

                        container_.push_front(v);
                    }

                    notempty_c_.notify_one();
                }

                value_type pop_front(void)
                {
                    value_type v{};
                    {
                        std::unique_lock<std::mutex> lock(m_);
                        while (container_.empty())
                        {
                            notempty_c_.wait(lock);
                        }

                        v = container_.front();
                        container_.pop_front();
                    }

                    notfull_c_.notify_one();
                    return v;
                }

            private:
                std::mutex m_;
                std::condition_variable notfull_c_;
                std::condition_variable notempty_c_;
                container_T container_;
        };
    }
}
#endif
