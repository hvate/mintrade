/*
 * 2026 Hvate
 * All rights reserved.
 *
 * time_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_TIME_TIME_T__
#define __PLOUTUS_TIME_TIME_T__

#include "duration_t.h"

namespace ploutus
{
    namespace time
    {
        template <typename T, typename DERIVED>
        class time_t
        {
            public:
                explicit time_t(const T& t)
                  : t_(t)
                {
                }

                template <typename ...arg_Ts>
                explicit time_t(arg_Ts... paras) : t_(paras...)
                {
                }

                time_t(const time_t&) = default;
                time_t& operator = (const time_t&) = default;

                virtual ~time_t()
                {
                }

                operator T() const
                {
                    return t_;
                }

                friend bool operator == (const time_t& t1, const time_t& t2)
                {
                    return t1.t_ == t2.t_;
                }

                friend bool operator != (const time_t& t1, const time_t& t2)
                {
                    return t1.t_ != t2.t_;
                }

                friend bool operator < (const time_t& t1, const time_t& t2)
                {
                    return t1.t_ < t2.t_;
                }

                friend bool operator >(const time_t& t1, const time_t& t2)
                {
                    return t1.t_ > t2.t_;
                }

                friend bool operator <= (const time_t& t1, const time_t& t2)
                {
                    return t1.t_ <= t2.t_;
                }

                friend bool operator >= (const time_t& t1, const time_t& t2)
                {
                    return t1.t_ >= t2.t_;
                }

                friend duration_t operator - (const time_t& t1, const time_t& t2)
                {
                    return (t1.t_ - t2.t_);
                }

                friend DERIVED operator - (const time_t& t1, const duration_t& t2)
                {
                    return DERIVED(t1.t_ - t2);
                }

                friend DERIVED operator + (const DERIVED& t, const duration_t& d)
                {
                    return DERIVED(t.t_ + d);
                }

                DERIVED& operator += (const duration_t& d)
                {
                    t_ += d;
                    return *static_cast<DERIVED*>(this);
                }

            private:
                T t_;
        };
    }
}
#endif
