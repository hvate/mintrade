/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_mapping_t — REM EES 深度行情到 protobuf 的时间戳与交易日映射。
 */
#ifndef __REM_MD_MAPPING_T__
#define __REM_MD_MAPPING_T__

#include "EESQuoteDefine.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>

#include <string>
#include <iomanip>
#include <sstream>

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

            template<>
            struct to_l5_market_data_t<EESMarketDepthQuoteData>
              : public to_ex_market_data_t<EESMarketDepthQuoteData>
            {
                void operator()(market_data_t& to, const EESMarketDepthQuoteData& from, uint64_t nano_since_epoch)
                {
                    to_ex_market_data_t<EESMarketDepthQuoteData>::operator()(to, from, nano_since_epoch);
                    auto bid2 = to.bid_size() > 1 ? to.mutable_bid(1) : to.add_bid();
                    auto ask2 = to.ask_size() > 1 ? to.mutable_ask(1) : to.add_ask();
                    bid2->set_price(from.BidPrice2);
                    bid2->set_volume(from.BidVolume2);
                    ask2->set_price(from.AskPrice2);
                    ask2->set_volume(from.AskVolume2);

                    auto bid3 = to.bid_size() > 2 ? to.mutable_bid(2) : to.add_bid();
                    auto ask3 = to.ask_size() > 2 ? to.mutable_ask(2) : to.add_ask();
                    bid3->set_price(from.BidPrice3);
                    bid3->set_volume(from.BidVolume3);
                    ask3->set_price(from.AskPrice3);
                    ask3->set_volume(from.AskVolume3);

                    auto bid4 = to.bid_size() > 3 ? to.mutable_bid(3) : to.add_bid();
                    auto ask4 = to.ask_size() > 3 ? to.mutable_ask(3) : to.add_ask();
                    bid4->set_price(from.BidPrice4);
                    bid4->set_volume(from.BidVolume4);
                    ask4->set_price(from.AskPrice4);
                    ask4->set_volume(from.AskVolume4);

                    auto bid5 = to.bid_size() > 4 ? to.mutable_bid(4) : to.add_bid();
                    auto ask5 = to.ask_size() > 4 ? to.mutable_ask(4) : to.add_ask();
                    bid5->set_price(from.BidPrice5);
                    bid5->set_volume(from.BidVolume5);
                    ask5->set_price(from.AskPrice5);
                    ask5->set_volume(from.AskVolume5);
                }
            };
        }
    }
}

#endif
