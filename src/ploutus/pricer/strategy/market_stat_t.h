/*
 * Copyrights (c) 2016 Ping Xu
 * Add a comment to this line
 * All rights reserved.
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_MARKET_STAT_T__
#define __PLOUTUS_PRICER_STRATEGY_MARKET_STAT_T__

#include <stdint.h>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            struct market_stat_t
            {
                uint64_t  lastupdate;
                double     lastprice;
                double     bidprice1;
                double     askprice1;
                double        mid_px;
                int       bidvolume1;
                int       askvolume1;
            };

            struct bar_t
            {
                uint64_t       stime;
                uint64_t       etime;
                double       open_px;
                double       high_px;
                double        low_px;
                double       last_px;
                uint64_t     svolume;
                uint64_t     evolume;
            };

            struct signal_stat_t
            {
                uint64_t  lastupdate;
                uint64_t     md_time;
                uint64_t  local_time;
                double  signal_value;
                double     raw_value;
                double        mid_px;
            };

            struct bigsig_stat_t
            {
                uint64_t     md_time;
                uint64_t bigsig_time;
                double  bigsig_value;
                double     bigsig_px;
                bool           valid;
            };
        }
    }
}

#endif
