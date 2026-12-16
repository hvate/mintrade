/*
 * 2026 Hvate
 * All rights reserved.
 *
 * serializer_i / deserializer_i — 按字段顺序写、读一条记录的接口：派生类实现 double、int64、uint64、string 四种字段的读写，以及一条记录的开始和结束。
 */
#ifndef __PLOUTUS_I_SERIALIZER_I__
#define __PLOUTUS_I_SERIALIZER_I__

#include "ploutus/time/calendar_time_t.h"

#include <cstdint>
#include <type_traits>

namespace ploutus
{
    namespace i
    {
        class serializable_i;
        class serializer_i
        {
            public:
                serializer_i& prepare();

                template <typename V>
                serializer_i& emit(const V& v)
                {
                    do_emit(v);
                    return *this;
                }

                serializer_i& commit();
                virtual ~serializer_i();

            private:
                virtual void do_prepare();
                virtual void do_commit();
                void do_emit(const serializable_i&);
                virtual void do_emit(const double&) = 0;
                virtual void do_emit(const int64_t&) = 0;
                virtual void do_emit(const uint64_t&) = 0;
                virtual void do_emit(const std::string&) = 0;
        };

        class deserializer_i
        {
            public:
                deserializer_i& refresh();

                template <typename V>
                deserializer_i& absorb(V& v)
                {
                    if (!is_end()) do_absorb(v);
                    return *this;
                }

                virtual bool is_end();
                deserializer_i& finish();
                virtual ~deserializer_i();

            private:
                virtual void do_finish();
                virtual void do_refresh();
                void do_absorb(serializable_i& v);
                virtual void do_absorb(double&) = 0;
                virtual void do_absorb(int64_t&) = 0;
                virtual void do_absorb(uint64_t&) = 0;
                virtual void do_absorb(std::string&) = 0;
        };
    }
}

#endif
