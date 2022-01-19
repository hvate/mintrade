/*
 * Copyright 2017 Yan Yun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */
#ifndef __PLOUTUS_TIME_UTILS__
#define __PLOUTUS_TIME_UTILS__

#include "calendar_time_t.h"

namespace ploutus
{
    namespace time
    {
        static const uint64_t sec_to_nano = 1000000000;
        
        // for overnight session such as "21:00-01:00"
        // we consider it as "21:00-25:00"
        // add 24 hours for all timestamps before 6AM
        static inline uint64_t nano_in_day(uint64_t nanos)
        {
            uint64_t nanos_ = nanos % (24ULL*60*60*sec_to_nano);
            return (nanos_ > 6ULL*60*60*sec_to_nano) ?
                nanos_ : nanos_+24ULL*60*60*sec_to_nano ;
        }

        static inline bool nano_is_day(uint64_t nanos)
        {
            uint64_t nanos_ = nano_in_day(nanos % (24ULL*60*60*sec_to_nano));
            return (nanos_ > 6ULL*60*60*sec_to_nano
                    && nanos_ < 16ULL*60*60*sec_to_nano);
        }

        static inline bool nano_is_nite(uint64_t nanos)
        {
            uint64_t nanos_ = nanos % (24ULL*60*60*sec_to_nano);
            return (nanos_ >= 21ULL*60*60*sec_to_nano ||
                    nanos_ < 3ULL*60*60*sec_to_nano);
        }
        
        // str format could be "HH:MM" or "HH:MM:SS"
        // timestamps before 6AM will be adjusted by 24 hours
        // ie., 1AM will be considered as 25:00
        static inline uint64_t str2nano(const std::string & str)
        {
            auto hours = std::stoull(str.substr(0, str.find(":")));
            auto mins_secs = str.substr(str.find(":") + 1);

            auto found = mins_secs.find(":");
            //str format is "HH:MM"
            if (found==std::string::npos)
            {
                auto mins = std::stoull(mins_secs);
                auto secs = 0;
                return nano_in_day(((hours * 60 + mins) * 60 + secs )* sec_to_nano);
            }
            //str format is "HH:MM:SS"
            else
            {
                auto mins = std::stoull(mins_secs.substr(0, mins_secs.find(":")));
                auto secs = std::stoull(mins_secs.substr(mins_secs.find(":")+1));
                return nano_in_day(((hours * 60 + mins) * 60 + secs )* sec_to_nano);
            }
        }

        static inline std::string nano_to_string(uint64_t nanos)
        {
            return std::string(ploutus::time::calendar_time_t::from_nano_since_epoch(nanos));
        }
        
        

    }
}

#endif
