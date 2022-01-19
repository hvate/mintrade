/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved
 *  
 * @author Ping Xu
 */

#ifndef __PLOUTUS_TIME_CLOCK_RANGE_T__
#define __PLOUTUS_TIME_CLOCK_RANGE_T__

#include <string>

namespace ploutus
{
    namespace time
    {
        class clock_range_t
        {
            public:
                /**
                 * @param start "HH:MM:SS" or "HH:MM"
                 * @param end "HH:MM:SS" or "HH:MM"
                 */
                clock_range_t(
                    const std::string &start,
                    const std::string &end);
                /**
                 * @param start_end "HH:MM:SS-HH:MM:SS" or "HH:MM-HH:MM"
                 */
                clock_range_t(const std::string &start_end="00:00:00-00:00:00");         
                bool is_within(uint64_t nano_since_epoch);
                bool is_after(uint64_t nano_since_epoch);
                bool is_before(uint64_t nano_since_epoch);
                uint64_t get_start()
                {
                    return start_;
                }

                uint64_t get_end()
                {
                    return end_;
                }
                void set_range(
                    const std::string &start,
                    const std::string &end);
            private:
                uint64_t start_;
                uint64_t end_;
        };
    }
}

#endif
