/*
 * 2026 Hvate
 * All rights reserved.
 *
 * CTP 委托撤余与逐笔成交回报的订单状态更新。
 */
#ifndef __CTP_ORDER_REPORT_H__
#define __CTP_ORDER_REPORT_H__

#include "protobuf/order_t.pb.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace ctp
{
    inline std::string_view order_ref_digits(std::string_view ref)
    {
        const auto first = ref.find_first_not_of(' ');
        return first == std::string_view::npos ? std::string_view{} : ref.substr(first);
    }

    // 下单会话键形如 "交易日/FrontID/SessionID"。OrderRef 只在会话内唯一，
    // 私有流会推送同一投资者所有会话的委托，必须核对 FrontID 与 SessionID。
    // 未记录会话的订单无从核对，保持放行。
    inline bool order_session_matches(std::string_view broker_session, int front_id, int session_id)
    {
        if (broker_session.empty())
        {
            return true;
        }
        const std::string suffix = "/" + std::to_string(front_id) + "/" + std::to_string(session_id);
        return broker_session.size() > suffix.size()
            && broker_session.substr(broker_session.size() - suffix.size()) == suffix;
    }

    // 成交回报不带会话，只能用交易所订单号核对；交易所订单号未知时无法确认归属，拒绝。
    // known_exchange 为空表示未登记交易所代码，此时只比对交易所订单号。
    inline bool trade_matches_order(std::string_view order_sys_id, std::string_view exchange,
        std::string_view known_order_sys_id, std::string_view known_exchange)
    {
        if (known_order_sys_id.empty() || order_sys_id != known_order_sys_id)
        {
            return false;
        }
        return known_exchange.empty() || exchange == known_exchange;
    }

    // 查询委托先按原会话确认；成交表通过交易所订单号与该委托关联。
    template <typename Order, typename Trade>
    bool belongs_to_exchange_order(const Order& order, const Trade& trade)
    {
        return trade.TradeID[0] && trade.Volume > 0 && trade.Direction == order.Direction
            && order.OrderSysID[0] && order.ExchangeID[0] && order.TradingDay[0]
            && std::strcmp(order.OrderSysID, trade.OrderSysID) == 0
            && std::strcmp(order.ExchangeID, trade.ExchangeID) == 0
            && std::strcmp(order.TradingDay, trade.TradingDay) == 0
            && std::strcmp(order.InstrumentID, trade.InstrumentID) == 0;
    }

    inline bool apply_cancel_report(int64_t expected_filled, ploutus::protobuf::order_result_t& result)
    {
        using ploutus::protobuf::order_result_t;
        // 委托回报确认撤余，成交量和均价由逐笔成交回报累计。
        const auto target = result.target_vo();
        if (target > 0 ? expected_filled < result.filled_volume() || expected_filled > target
                       : expected_filled > result.filled_volume() || expected_filled < target)
        {
            return false;
        }
        const int64_t canceled = target - expected_filled;
        if (target > 0 ? canceled < result.cancel_volume() : canceled > result.cancel_volume())
        {
            return false;
        }
        result.set_cancel_ready(false);
        const int64_t cancel_delta = canceled - result.cancel_volume();
        result.set_cancel(cancel_delta);
        result.set_cancel_volume(canceled);
        result.set_remain_volume(expected_filled - result.filled_volume());
        result.set_done(result.remain_volume() == 0);
        result.set_status(expected_filled != 0 ? order_result_t::PARTIAL : order_result_t::CANCEL);
        return result.done() || cancel_delta != 0;
    }

    inline void apply_fill_report(int64_t volume, double price, ploutus::protobuf::order_result_t& result)
    {
        using ploutus::protobuf::order_result_t;
        result.set_volume(volume);
        result.set_price(price);
        result.set_filled_volume(result.filled_volume() + volume);
        result.set_remain_volume(result.remain_volume() - volume);
        result.set_done(result.remain_volume() == 0);
        result.set_status(result.done() && result.cancel_volume() == 0
            ? order_result_t::FILLED
            : order_result_t::PARTIAL);
    }
} // namespace ctp

#endif
