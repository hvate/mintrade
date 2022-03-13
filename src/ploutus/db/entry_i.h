/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_DB_ENTRY_I__
#define __PLOUTUS_DB_ENTRY_I__

#include "../time/calendar_time_t.h"
#include "../i/serializable_i.h"

namespace ploutus
{
    namespace db
    {
        class entry_i : public i::serializable_i
        {
        public:
            entry_i(const time::calendar_time_t & time);
            time::calendar_time_t get_time() const;
            entry_i(const entry_i &) = default;
            entry_i & operator = (const entry_i &) = default;

            friend bool operator == (const entry_i & e1, const entry_i & e2)
            {
                return e1.time_ == e2.time_;
            }
            virtual ~entry_i() { }

        private:
            virtual void do_serialize(i::serializer_i & s) const final;
            virtual void do_deserialize(i::deserializer_i & d) final;

        private:
            time::calendar_time_t time_;
        };
    }
}

#endif
