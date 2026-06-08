/*
 * 2026 Hvate
 * All rights reserved.
 *
 * REM EES depth tick -> protobuf timestamp / trading-day traits.
 */
#ifndef __REM_MD_MAPPING_T__
#define __REM_MD_MAPPING_T__

#include "EESQuoteDefine.h"
#include "ploutus/exchange/ftdc/md_exchange_imp_t.h"

#include <iomanip>
#include <sstream>
#include <string>

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct md_traits<EESMarketDepthQuoteData>
            {
                static std::string to_date(const EESMarketDepthQuoteData& data)
                {
                    return std::string(data.TradingDay);
                }

                static std::string to_time(const EESMarketDepthQuoteData& data)
                {
                    std::ostringstream oss;
                    const std::string time = sizeof(data.UpdateTime) == 8
                        ? std::string(data.UpdateTime, data.UpdateTime + 8)
                        : std::string(data.UpdateTime);
                    oss << time
                        << '.'
                        << std::setfill('0') << std::setw(3)
                        << static_cast<uint16_t>(data.UpdateMillisec);
                    return oss.str();
                }
            };

            template<>
            struct md_day_traits<EESMarketDepthQuoteData>
            {
                static std::string to_trade_day(const EESMarketDepthQuoteData& data)
                {
                    return md_traits<EESMarketDepthQuoteData>::to_date(data);
                }
            };
        }
    }
}

#endif
