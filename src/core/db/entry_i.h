/*
 * 2026 Hvate
 * All rights reserved.
 *
 * entry_i — 库里一条记录的基类：带时间戳，序列化时先写日期、时间两列，再写派生类自己的字段。
 */
#ifndef __PLOUTUS_DB_ENTRY_I__
#define __PLOUTUS_DB_ENTRY_I__

#include "ploutus/time/calendar_time_t.h"
#include "ploutus/interface/serializable_i.h"

namespace ploutus
{
    namespace db
    {
        class entry_i : public i::serializable_i
        {
            public:
                explicit entry_i(const time::calendar_time_t& time);
                entry_i(const entry_i&) = default;
                entry_i& operator = (const entry_i&) = default;

                time::calendar_time_t get_time() const;
                friend bool operator == (const entry_i& e1, const entry_i& e2)
                {
                    return e1.time_ == e2.time_;
                }

                virtual ~entry_i() { }

            private:
                virtual void do_deserialize(i::deserializer_i& d) final;
                virtual void do_serialize(i::serializer_i& s) const final;

            private:
                time::calendar_time_t time_;
        };
    }
}

#endif
