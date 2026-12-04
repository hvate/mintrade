/*
 * 2026 Hvate
 * All rights reserved.
 *
 * market_data_t — 跨层共享的原生行情快照类型（header-only）。
 *
 * 放在 types/ 而非 signal/：trade 与 exchange 都持有该类型，
 * 若留在 signal/ 会造成底层模块反向依赖服务层。
 */
#ifndef __PLOUTUS_TYPES_MARKET_DATA_T__
#define __PLOUTUS_TYPES_MARKET_DATA_T__

#include <cmath>
#include <atomic>
#include <string>

namespace ploutus
{
    namespace types
    {
        struct market_data_t
        {
            market_data_t() 
              : timestamps{}, lastprice{0.0}, volume{0}, turnover{0.0}, openinterest{0}, bid{}, ask{}, 
                max_price{0.0}, min_price{0.0}, open_price{NAN}, lowest_price{NAN}, highest_price{NAN}, is_accept{false}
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
            std::atomic<double> lowest_price;
            std::atomic<double> highest_price;
            bool is_accept;
        };
    } // namespace types
} // namespace ploutus

#endif
