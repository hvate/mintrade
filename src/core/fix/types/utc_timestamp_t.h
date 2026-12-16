/*
 * 2026 Hvate
 * All rights reserved.
 *
 * utc_timestamp_t — FIX 的 UTCTimestamp 字段：保存自 epoch 起的纳秒数，可与 calendar_time_t 互转。
 */
#ifndef __PLOUTUS_FIX_TYPES_UTC_TIMESTAMP_T__
#define __PLOUTUS_FIX_TYPES_UTC_TIMESTAMP_T__

#include <ploutus/time/calendar_time_t.h>

namespace ploutus
{
    namespace fix
    {
        namespace types
        {
            class utc_timestamp_t
            {
                public:
                    utc_timestamp_t() = default;
                    explicit utc_timestamp_t(const time::calendar_time_t& time)
                      : nano_since_epoch_(time.nano_since_epoch())
                    {
                    }

                    explicit utc_timestamp_t(uint64_t nano_since_epoch)
                      : nano_since_epoch_(nano_since_epoch)
                    {
                    }

                    uint64_t nano_since_epoch() const
                    {
                        return nano_since_epoch_;
                    }

                    operator time::calendar_time_t() const
                    {
                        return time::calendar_time_t::from_nano_since_epoch(nano_since_epoch_);
                    }

                private:
                    uint64_t nano_since_epoch_ = 0;
            };
        }
    }
}

#endif
