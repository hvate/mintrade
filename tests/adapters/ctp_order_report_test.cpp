/*
 * Unit tests for CTP OrderRef parsing and order reports.
 */

#include <catch.hpp>

#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"
#include "ctp_order_report.h"
#include "ThostFtdcUserApiStruct.h"

using ploutus::exchange::ftdc::parse_order_ref_id;
using ploutus::protobuf::order_result_t;

TEST_CASE("CTP OrderRef parse_order_ref_id decimal", "[adapter][ctp][orderref]")
{
    REQUIRE(parse_order_ref_id("         1") == 1u);
    REQUIRE(parse_order_ref_id("        10") == 10u);
    REQUIRE(parse_order_ref_id("        42") == 42u);
    REQUIRE(parse_order_ref_id("       255") == 255u);
    REQUIRE(parse_order_ref_id("   ") == 0u);
}

TEST_CASE("CTP OrderRef hex mismatch guard", "[adapter][ctp][orderref]")
{
    // OrderRef 按十进制解析："10" 是 10，不能按十六进制读成 16
    REQUIRE(parse_order_ref_id("        10") != 16u);
}

TEST_CASE("CTP partial fill and cancel finish in either callback order", "[adapter][ctp]")
{
    for (const int64_t sign : { 1, -1 })
    {
        order_result_t cancel_first;
        cancel_first.set_target_vo(3 * sign);
        cancel_first.set_remain_volume(3 * sign);
        auto trade_first = cancel_first;

        REQUIRE(ctp::apply_cancel_report(sign, cancel_first));
        REQUIRE_FALSE(cancel_first.done());
        REQUIRE(cancel_first.filled_volume() == 0);
        REQUIRE(cancel_first.remain_volume() == sign);
        REQUIRE(cancel_first.cancel() == 2 * sign);
        REQUIRE_FALSE(ctp::apply_cancel_report(sign, cancel_first));
        REQUIRE(cancel_first.cancel() == 0);
        ctp::apply_fill_report(sign, 100.0, cancel_first);
        REQUIRE(cancel_first.volume() == sign);
        REQUIRE(cancel_first.price() == 100.0);

        ctp::apply_fill_report(sign, 100.0, trade_first);
        REQUIRE_FALSE(trade_first.done());
        REQUIRE(trade_first.remain_volume() == 2 * sign);
        trade_first.set_volume(0); // FTDC 在处理每条回报前清零本次增量。
        REQUIRE(ctp::apply_cancel_report(sign, trade_first));
        REQUIRE(trade_first.cancel() == 2 * sign);

        for (const auto* result : { &cancel_first, &trade_first })
        {
            REQUIRE(result->done());
            REQUIRE(result->status() == order_result_t::PARTIAL);
            REQUIRE(result->filled_volume() == sign);
            REQUIRE(result->cancel_volume() == 2 * sign);
            REQUIRE(result->remain_volume() == 0);
        }
    }
}

TEST_CASE("CTP matches padded OrderRef and ignores obsolete cancellation totals", "[adapter][ctp]")
{
    REQUIRE(ctp::order_ref_digits("     17") == ctp::order_ref_digits("17"));
    REQUIRE(ctp::order_ref_digits("     17") != ctp::order_ref_digits("171"));
    for (const int64_t sign : { 1, -1 })
    {
        order_result_t result;
        result.set_target_vo(3 * sign);
        result.set_filled_volume(2 * sign);
        result.set_remain_volume(sign);
        REQUIRE_FALSE(ctp::apply_cancel_report(sign, result));
        REQUIRE(result.cancel_volume() == 0);
        REQUIRE(result.remain_volume() == sign);
        REQUIRE(ctp::apply_cancel_report(2 * sign, result));
        REQUIRE_FALSE(result.cancel_ready());
        REQUIRE(result.done());
    }
}

TEST_CASE("CTP trade reconciliation checks the exchange order identity", "[adapter][ctp]")
{
    CThostFtdcOrderField order{};
    CThostFtdcTradeField trade{};
    std::strcpy(order.InstrumentID, "rb");
    std::strcpy(trade.InstrumentID, "rb");
    std::strcpy(order.ExchangeID, "SHFE");
    std::strcpy(trade.ExchangeID, "SHFE");
    std::strcpy(order.OrderSysID, "123");
    std::strcpy(trade.OrderSysID, "123");
    std::strcpy(order.TradingDay, "20261209");
    std::strcpy(trade.TradingDay, "20261209");
    std::strcpy(trade.TradeID, "456");
    trade.Volume = 1;
    REQUIRE(ctp::belongs_to_exchange_order(order, trade));
    std::strcpy(trade.TradingDay, "20261208");
    REQUIRE_FALSE(ctp::belongs_to_exchange_order(order, trade));
    std::strcpy(trade.TradingDay, order.TradingDay);
    std::strcpy(trade.ExchangeID, "DCE");
    REQUIRE_FALSE(ctp::belongs_to_exchange_order(order, trade));
}

TEST_CASE("CTP order report must come from the session that placed the order", "[adapter][ctp][session]")
{
    const std::string session = "20261209/3/123456";

    REQUIRE(ctp::order_session_matches(session, 3, 123456));
    // 同一 OrderRef 来自其他终端或重连前的旧会话
    REQUIRE_FALSE(ctp::order_session_matches(session, 3, 654321));
    REQUIRE_FALSE(ctp::order_session_matches(session, 4, 123456));
    // 后缀相同但数字不同，不能误判
    REQUIRE_FALSE(ctp::order_session_matches(session, 3, 23456));
    // 未登记会话的订单无从核对
    REQUIRE(ctp::order_session_matches("", 3, 654321));
}

TEST_CASE("CTP trade report must match the order's exchange order id", "[adapter][ctp][session]")
{
    REQUIRE(ctp::trade_matches_order("      1001", "SHFE", "      1001", "SHFE"));
    REQUIRE(ctp::trade_matches_order("      1001", "SHFE", "      1001", ""));
    // 其他会话撞上 OrderRef 的成交
    REQUIRE_FALSE(ctp::trade_matches_order("      2002", "SHFE", "      1001", "SHFE"));
    REQUIRE_FALSE(ctp::trade_matches_order("      1001", "DCE", "      1001", "SHFE"));
    // 交易所订单号尚未登记时无法确认归属
    REQUIRE_FALSE(ctp::trade_matches_order("      1001", "SHFE", "", ""));
}
