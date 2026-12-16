/*
 * Unit tests for CTP market data mapping.
 */

#include "adapter_mapping_fixture.h"
#include "md_mapping_t.h"

#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/time/calendar_time_t.h>

#include <cstdio>
#include <cstring>

#include <catch.hpp>

using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::market_data_t;
using ploutus::time::calendar_time_t;

namespace
{
    void fill_ctp_depth(CThostFtdcDepthMarketDataField& from)
    {
        adapter_test::zero_struct(from);
        std::strncpy(from.InstrumentID, "rb1705", sizeof(from.InstrumentID) - 1);
        std::snprintf(from.TradingDay, sizeof(from.TradingDay), "%s", "20161111");
        std::snprintf(from.ActionDay, sizeof(from.ActionDay), "%s", "20161111");
        std::snprintf(from.UpdateTime, sizeof(from.UpdateTime), "%s", "09:30:00");
        from.UpdateMillisec = 500;
        from.LastPrice = 3200.5;
        from.Volume = 12345;
        from.Turnover = 9876543.0;
        from.OpenInterest = 456789.0;
        from.UpperLimitPrice = 3500.0;
        from.LowerLimitPrice = 2900.0;
        from.OpenPrice = 3190.0;
        from.HighestPrice = 3210.0;
        from.LowestPrice = 3180.0;
        from.BidPrice1 = 3200.0;
        from.BidVolume1 = 10;
        from.AskPrice1 = 3201.0;
        from.AskVolume1 = 11;
        from.BidPrice2 = 3199.0;
        from.BidVolume2 = 20;
        from.AskPrice2 = 3202.0;
        from.AskVolume2 = 21;
        from.BidPrice3 = 3198.0;
        from.BidVolume3 = 30;
        from.AskPrice3 = 3203.0;
        from.AskVolume3 = 31;
        from.BidPrice4 = 3197.0;
        from.BidVolume4 = 40;
        from.AskPrice4 = 3204.0;
        from.AskVolume4 = 41;
        from.BidPrice5 = 3196.0;
        from.BidVolume5 = 50;
        from.AskPrice5 = 3205.0;
        from.AskVolume5 = 51;
    }

} // namespace

TEST_CASE("CTP depth tick maps to market_data_t L5", "[adapter][ctp][smoke]")
{
    CThostFtdcDepthMarketDataField raw{};
    fill_ctp_depth(raw);

    const uint64_t now = calendar_time_t::local_time().nano_since_epoch();
    market_data_t md;
    to_l5_market_data_t<CThostFtdcDepthMarketDataField>{}(md, raw, now);

    REQUIRE(md.contract() == "rb1705");
    REQUIRE(md.tradingday() == "20161111");
    REQUIRE(md.lastprice() == Approx(3200.5));
    REQUIRE(md.volume() == 12345);
    REQUIRE(md.turnover() == Approx(9876543.0));
    REQUIRE(md.openinterest() == Approx(456789.0));
    REQUIRE(md.max_price() == Approx(3500.0));
    REQUIRE(md.min_price() == Approx(2900.0));
    REQUIRE(md.bid_size() == 5);
    REQUIRE(md.ask_size() == 5);
    REQUIRE(md.bid(0).price() == Approx(3200.0));
    REQUIRE(md.bid(4).volume() == 50);
    REQUIRE(md.ask(4).price() == Approx(3205.0));
    REQUIRE(md.timestamps().exchange() > 0);
    REQUIRE(md.timestamps().dataserver() == now);
}

TEST_CASE("CTP ftdc time helpers", "[adapter][ctp][smoke]")
{
    char hms[9];
    ftdc_write_hms(hms, 9, 30, 5);
    REQUIRE(std::string(hms) == "09:30:05");

    char day[9];
    ftdc_write_yyyymmdd(day, 20161111);
    REQUIRE(std::string(day) == "20161111");
}
