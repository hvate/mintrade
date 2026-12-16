/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_market_t 实现 — bridge 默认仿真 Td（即时全成 + slippage）。
 *
 * 链路：Ts PLC_ORD → send → NEW + 入队 → tick 末 process_orders → ACCEPT/FILLED → Ts。
 * recv 不撮合；PUB_MKT 触发 process_orders 由 td_sim_i/bridge 在外部调用。
 * 详见 td_market_t.h 与 exchange/README.md §td_market_t。
 */

#include "td_market_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/symbol_parser_t.h"

using namespace ploutus::exchange;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

static const char* const k_log_tag = "[td_market]";

td_market_t::td_market_t(std::shared_ptr<ploutus::i::sender_i> md_server, double slippage_in_tick)
  : td_sim_i(md_server), slippage_in_tick_(slippage_in_tick)
{
}

td_market_t::~td_market_t()
{
}

// ACK/PUB_MKT 调试日志；本类不在 recv 内调用 process_orders。
void td_market_t::recv(const ploutus::protobuf::msg_t& msg)
{
    if(msg.type == msg_t::PUB_MKT)
    {
        PLOUTUS_LOGD("{} recv PUB_MKT", k_log_tag);
    }
    else if (msg.type == msg_t::ACK_MKT)
    {
        PLOUTUS_LOGD("{} recv ACK_MKT", k_log_tag);
    }
}
    
// 遍历 filled_order_ 合约键，reset_stat 清零 cancel/filled/rejected 统计；返回 false（无后续重置步骤）。
bool td_market_t::reset()
{
    for (const auto& it : filled_order_)
    {
        PLOUTUS_LOGD("{} reset stat for contract {}",k_log_tag, it.first);
        reset_stat(it.first);
    }
    return false;
}

// PLC_ORD：查/缓存 ticksize → response_ack(NEW) → 入队 orders_。
// slippage_in_tick_==0 时 ticksize 置 0，跳过 symbol 解析。
void td_market_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    // 策略直连仿真柜台时会收到 PRC_LMT：涨跌停只给 Ts 用
    if (req.type == msg_t::PRC_LMT) return;

    assert(req.type == msg_t::PLC_ORD);
    double ticksize;
    const place_order_t& proto_order = *static_cast<const place_order_t*>(req.buf);
    std::string contract = proto_order.contract();
    if (slippage_in_tick_ == 0)
    {
        // 滑点为 0 时用不到最小变动价位，合约可以不在 symbol 配置里
        ticksize = 0.0;
    }
    else
    {
        if (ticksize_map_.find(contract) == ticksize_map_.end())
        {
            ticksize = symbol_parser_t::get_ticksize(symbol_parser_t::get_symbol(contract));
            ticksize_map_[contract] = ticksize;
        }
        else
        {
            ticksize = ticksize_map_[contract];
        }
    }
    order_result_t result;
    response_ack(proto_order, receptor, result);
    orders_.push(std::shared_ptr<order_t>(new order_t {ticksize, proto_order.price(), proto_order.volume(), result, receptor}));
}

// FIFO 弹出 orders_：ACCEPT → 按 slippage 调价 FILLED → 更新 filled_order_/filled_qty_ → done。
void td_market_t::process_orders()
{
    while (!orders_.empty())
    {
        auto order = orders_.front();
        orders_.pop();

        auto ticksize = order->ticksize;
        auto price = order->price;
        auto volume = order->volume;
        auto& result = order->result;
        auto& receptor = order->receptor;
        auto contract = result.contract();

        msg_t rsp = {msg_t::ORD_STS, &result};
        result.set_status(order_result_t::ACCEPT);
        receptor->recv(rsp);

        double filled_price = price + (volume > 0 ? slippage_in_tick_*ticksize : - slippage_in_tick_*ticksize);
        result.set_status(order_result_t::FILLED);
        result.set_volume(volume);
        result.set_cancel(0);
        result.set_filled_volume(volume);
        result.set_cancel_volume(0);
        result.set_remain_volume(0);
        result.set_price(filled_price);
        result.set_avg_filled_px(filled_price);

        if (filled_order_.find(contract) == filled_order_.end()) reset_stat(contract);
        filled_order_[contract] += 1;
        filled_qty_[contract] += std::abs(result.filled_volume());
        PLOUTUS_LOGD("{} order FILLED {} CANCEL {} REMAIN {} target_price {} filled_price {}", k_log_tag, result.filled_volume(), result.cancel_volume(), result.remain_volume(), price, result.price());

        result.set_done(true);
        receptor->recv(rsp);
    }
}

// 填充 order_result_t 并推送 NEW ORD_STS；local_id 为本机纳秒时间戳。
void td_market_t::response_ack(const place_order_t& proto_order, std::shared_ptr<receptor_i> receptor, order_result_t& result)
{
    result.set_status(order_result_t::NEW);
    result.set_time_condition(proto_order.time_condition());
    result.set_contract(proto_order.contract());
    result.set_direction(proto_order.direction());
    result.set_exchange_id("td_market_t");
    result.set_price(NAN);
    result.set_volume(0);
    result.set_cancel(0);
    result.set_filled_volume(0);
    result.set_cancel_volume(0);
    result.set_avg_filled_px(NAN);
    result.set_target_px(proto_order.price());
    result.set_target_vo(proto_order.volume());
        
    auto id = calendar_time_t::local_time().nano_since_epoch();

    result.set_local_id(id);
    result.set_timestamp(proto_order.timestamp());
    result.set_remain_volume(proto_order.volume());
    result.set_done(false);
    msg_t rsp = { msg_t::ORD_STS, &result};
    receptor->recv(rsp);
}

