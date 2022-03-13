/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_SIGNAL_MARKET_DATA_T__
#define __PLOUTUS_SIGNAL_MARKET_DATA_T__

#include <atomic>
#include <string>
#include <math.h>

namespace ploutus
{
    namespace signal
    {
        struct market_data_t
        {
            market_data_t():
                timestamps{},
                lastprice{0.0},
                volume{0},
                turnover{0.0},
                openinterest{0},
                bid{},
                ask{},
                max_price{0.0},
                min_price{0.0},
                open_price{NAN},    
                highest_price{NAN},
                lowest_price{NAN},
                is_accept{false}
            {
            }
            std::string contract;
            struct
            {
                std::atomic<uint64_t> exchange;
                std::atomic<uint64_t> dataserver;
            } timestamps;
            std::atomic<double> lastprice;
            std::atomic<int64_t> volume;
            std::atomic<double> turnover;
            std::atomic<int64_t> openinterest;
            struct
            {
                std::atomic<double> price;
                std::atomic<int64_t> volume;
            } bid[16], ask[16];
            std::atomic<double> max_price;
            std::atomic<double> min_price;
            std::atomic<double> open_price;
            std::atomic<double> highest_price;
            std::atomic<double> lowest_price;
            bool is_accept;
        };
    }
}

#endif
