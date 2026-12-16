/*
 * 2026 Hvate
 * All rights reserved.
 *
 * obj_pool — 线程安全的对象池：acquire 取出一个对象，智能指针析构时放回池里；池空时成批补充。
 */
#ifndef __PLOUTUS_UTILS_OBJ_POOL_T__
#define __PLOUTUS_UTILS_OBJ_POOL_T__

#include <mutex>
#include <stack>
#include <memory>
#include <algorithm>
#include <functional>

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
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (pool_.empty()) reserve_more();

                    ptr_t t(
                    pool_.top().release(),
                    [this](T* ptr)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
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
                std::mutex mutex_;
                std::stack<std::unique_ptr<T>> pool_;
        };
    }
}

#endif

