/*
 * Unit tests for REM market data mapping.
 */

#include <cstring>
#include <catch.hpp>

#include "EESQuoteDefine.h"
#include "adapter_mapping_fixture.h"
#include "../../src/adapters/rem/md_mapping_t.h"

#include "ploutus/time/calendar_time_t.h"
#include "ploutus/exchange/ftdc/md_exchange_imp_t.h"

using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::market_data_t;
using ploutus::time::calendar_time_t;

namespace
{
    void fill_rem_depth(EESMarketDepthQuoteData& from)
    {
        adapter_test::zero_struct(from);
        std::strncpy(from.TradingDay, "20161111", sizeof(from.TradingDay));
        std::strncpy(from.InstrumentID, "rb1705", sizeof(from.InstrumentID) - 1);
        std::strncpy(from.UpdateTime, "10:15:30", sizeof(from.UpdateTime));
        from.UpdateMillisec = 250;
        from.LastPrice = 3210.0;
        from.Volume = 500;
        from.Turnover = 1605000.0;
        from.OpenInterest = 120000.0;
        from.UpperLimitPrice = 3400.0;
        from.LowerLimitPrice = 3000.0;
        from.OpenPrice = 3200.0;
        from.HighestPrice = 3220.0;
        from.LowestPrice = 3190.0;
        from.BidPrice1 = 3209.0;
        from.BidVolume1 = 8;
        from.AskPrice1 = 3211.0;
        from.AskVolume1 = 9;
        from.BidPrice2 = 3208.0;
        from.BidVolume2 = 7;
        from.AskPrice2 = 3212.0;
        from.AskVolume2 = 6;
        from.BidPrice3 = 3207.0;
        from.BidVolume3 = 5;
        from.AskPrice3 = 3213.0;
        from.AskVolume3 = 4;
        from.BidPrice4 = 3206.0;
        from.BidVolume4 = 3;
        from.AskPrice4 = 3214.0;
        from.AskVolume4 = 2;
        from.BidPrice5 = 3205.0;
        from.BidVolume5 = 1;
        from.AskPrice5 = 3215.0;
        from.AskVolume5 = 1;
    }

} // namespace

TEST_CASE("REM EES depth tick maps to market_data_t", "[adapter][rem][smoke]")
{
    EESMarketDepthQuoteData raw{};
    fill_rem_depth(raw);

    const uint64_t now = calendar_time_t::local_time().nano_since_epoch();
    market_data_t md;
    to_l5_market_data_t<EESMarketDepthQuoteData>{}(md, raw, now);

    REQUIRE(md.contract() == "rb1705");
    REQUIRE(md.tradingday() == "20161111");
    REQUIRE(md.lastprice() == Approx(3210.0));
    REQUIRE(md.volume() == 500);
    REQUIRE(md.turnover() == Approx(1605000.0));
    REQUIRE(md.openinterest() == Approx(120000.0));
    REQUIRE(md.max_price() == Approx(3400.0));
    REQUIRE(md.min_price() == Approx(3000.0));
    REQUIRE(md.bid_size() >= 1);
    REQUIRE(md.ask_size() >= 1);
    REQUIRE(md.bid(0).price() == Approx(3209.0));
    REQUIRE(md.ask(0).volume() == 9);
    REQUIRE(md.bid_size() == 5);
    REQUIRE(md.ask_size() == 5);
    REQUIRE(md.bid(4).price() == Approx(3205.0));
    REQUIRE(md.ask(4).volume() == 1);
    REQUIRE(md.timestamps().exchange() > 0);
    REQUIRE(md.timestamps().dataserver() == now);
}

TEST_CASE("REM md_traits timestamp formatting", "[adapter][rem][smoke]")
{
    EESMarketDepthQuoteData raw{};
    fill_rem_depth(raw);
    REQUIRE(md_traits<EESMarketDepthQuoteData>::to_date(raw) == "20161111");
    REQUIRE(md_traits<EESMarketDepthQuoteData>::to_time(raw) == "10:15:30.250");
}
