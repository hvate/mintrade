/*
 * 2026 Hvate
 * All rights reserved.
 *
 * container_monitor — 有界阻塞容器包装：满时 push 阻塞、空时 pop 阻塞；用法见类注释。
 */
#ifndef __PLOUTUS_UTILS_CONTAINER_MONITOR_T__
#define __PLOUTUS_UTILS_CONTAINER_MONITOR_T__

#include <mutex>
#include <condition_variable>
#include <utility>

namespace ploutus
{
    namespace utils
    {
        /*
         * 有界阻塞容器包装：底层须实现 full()/empty()/push_front/push_back/front/pop_front（常用 boost::circular_buffer）。
         * push_back + pop_front → FIFO 队列；push_front + pop_front → 插队（下一个就取它）。
         * 满时 push 阻塞于 notfull_c_，空时 pop 阻塞于 notempty_c_；try_push_back 满时直接返回 false。
         * 主要用于 lf_thread_pool 的 task_/killed_ 队列（见 lf_thread_pool.h）。
         */
        template <typename container_T>
        class container_monitor
        {
            public:
                typedef typename container_T::value_type value_type;
                typedef typename container_T::size_type size_type;
                typedef const value_type& param_value_type;

            public:
                template <typename ...arg_Ts>
                container_monitor(arg_Ts... args) 
                  : container_(args...)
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

                void push_back(param_value_type v)
                {
                    {
                        std::unique_lock<std::mutex> lock(m_);
                        while (container_.full())
                        {
                            notfull_c_.wait(lock);
                        }

                        container_.push_back(v);
                    }

                    notempty_c_.notify_one();
                }

                /* 右值入队：元素移进容器，省一次拷贝。满时阻塞。 */
                void push_back(value_type&& v)
                {
                    {
                        std::unique_lock<std::mutex> lock(m_);
                        while (container_.full())
                        {
                            notfull_c_.wait(lock);
                        }

                        container_.push_back(std::move(v));
                    }

                    notempty_c_.notify_one();
                }

                /*
                 * 不阻塞的入队：满时返回 false，v 原样留给调用方（只有入队成功才移走）。
                 * @param v 要入队的元素
                 * @return 入队成功为 true
                 */
                bool try_push_back(value_type&& v)
                {
                    {
                        std::lock_guard<std::mutex> lock(m_);
                        if (container_.full()) return false;

                        container_.push_back(std::move(v));
                    }

                    notempty_c_.notify_one();
                    return true;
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

                        v = std::move(container_.front());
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
