/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_UTILS_CONTAINER_MONITOR_T__
#define __PLOUTUS_UTILS_CONTAINER_MONITOR_T__

#include <mutex>
#include <boost/thread/condition_variable.hpp>

namespace ploutus
{
    namespace utils
    {
        template <typename container_T>
        class container_monitor
        {
        public:
            typedef typename container_T::value_type value_type;
            typedef typename container_T::size_type size_type;
            typedef const value_type & param_value_type;

        public:
            template <typename ...arg_Ts>
            container_monitor(arg_Ts... paras) : container_(paras...)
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
            boost::condition_variable_any notfull_c_;
            boost::condition_variable_any notempty_c_;
            container_T container_;
        };
    }
}

#endif
