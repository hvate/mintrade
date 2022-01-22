/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_UTILS_OBJ_POOL_T__
#define __PLOUTUS_UTILS_OBJ_POOL_T__
#include <mutex>
#include <memory>
#include <stack>
#include <functional>
#include <algorithm>

namespace ploutus
{
    namespace utils
    {
        template <typename T>
        class obj_pool
        {
            public:
                using ptr_t = std::unique_ptr<T, std::function<void(T*)>>;

            public:
                obj_pool()
                {
                    reserve_more();
                }

                ptr_t acquire()
                {
                    std::unique_lock<std::mutex> lock(m_);
                    if (pool_.empty())
                    {
                        reserve_more();
                    }

                    ptr_t t(
                            pool_.top().release(),
                            [this](T* ptr)
                            {
                                std::unique_lock<std::mutex> lock(this->m_);
                                this->add(std::unique_ptr<T>(ptr));
                            });
                    pool_.pop();
                    return std::move(t);
                }

            private:
                void add(std::unique_ptr<T> t)
                {
                    pool_.push(std::move(t));
                }

                void reserve_more()
                {
                    for (size_t i = 0; i < 128; ++i)
                    {
                        add(std::unique_ptr<T>(new T));
                    }
                }

            private:
                std::mutex m_;
                std::stack<std::unique_ptr<T>> pool_;
        };
    }
}
#endif

