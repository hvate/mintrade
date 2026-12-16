/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_pats_t 实现 — PATS 排队优先级与盘口触价成交逻辑。
 *
 * 链路：PLC_ORD → response_ack → IOC/GFD 分支 → PUB_MKT 触价 results_ → process_orders 推送。
 * 不支持部分成交；详见 td_pats_t.h 与 exchange/README.md §td_pats_t。
 */

#include "td_pats_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"

using namespace ploutus::exchange;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::time::nano_to_string;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::order_result_t;

static const char* const k_log_tag = "[td_pats]";

// 将 protobuf market_data_t 一档盘口与 OHLC 字段同步至 types::market_data_t。
static void update_signal_md(ploutus::types::market_data_t& dst, const market_data_t& src)
{
    // dst 是 Ss 的共享行情，整条 tick 作为一次更新写入
    ploutus::types::market_data_update_t update(dst);
    dst.volume = src.volume();
    dst.turnover = src.turnover();
    dst.lastprice = src.lastprice();
    dst.openinterest = src.openinterest();
    dst.timestamps.exchange = src.timestamps().exchange();
    dst.timestamps.dataserver = src.timestamps().dataserver();

    if (src.bid_size() > 0)
    {
        dst.bid[0].price = src.bid(0).price();
        dst.bid[0].volume = src.bid(0).volume();
    }

    if (src.ask_size() > 0)
    {
        dst.ask[0].price = src.ask(0).price();
        dst.ask[0].volume = src.ask(0).volume();
    }

    if (src.has_max_price()) dst.max_price = src.max_price();

    if (src.has_min_price()) dst.min_price = src.min_price();

    if (src.has_lowest_price()) dst.lowest_price = src.lowest_price();

    if (src.has_highest_price()) dst.highest_price = src.highest_price();

    if (src.has_open_price()) dst.open_price = src.open_price();
}

td_pats_t::td_pats_t(std::shared_ptr<ploutus::i::sender_i> md_server)
  : td_sim_i(md_server), local_id_(0)
{
}

td_pats_t::~td_pats_t()
{
}

// 遍历 filled_order_ 合约键，reset_stat 清零 cancel/filled/rejected 统计；返回 false（无后续重置步骤）。
bool td_pats_t::reset()
{
    for (const auto& it : filled_order_)
    {
        PLOUTUS_LOGD("{} reset stat for contract {}", k_log_tag, it.first);
        reset_stat(it.first);
    }
    return false;
}

// PLC_ORD：response_ack → IOC 即时 FILLED；GFD 价穿盘即时 FILLED 否则挂 results_。
// ABT_ORD：response_cancel 并从 results_ 移除。
void td_pats_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    if (req.type == msg_t::PLC_ORD)
    {
        const place_order_t& proto_order = *static_cast<const place_order_t*>(req.buf);
        assert(market_data_.find(proto_order.contract()) != market_data_.end());

        local_id_++;
        order_result_t new_result;
        response_ack(proto_order, receptor, new_result);
        std::string contract = proto_order.contract();
        order_result_t result = new_result;
        double bid = market_data_[contract]->bid[0].price;
        double ask = market_data_[contract]->ask[0].price;

        if (proto_order.time_condition() == place_order_t::IOC)
        {
            result.set_target_px(result.remain_volume()>0 ? ask:bid);
            PLOUTUS_LOGI("{} order id {} IOC FILLED immediately contract {} volume {} target_px {} bid {} ask {}", k_log_tag, local_id_, contract, result.remain_volume(), result.target_px(), bid, ask);
            response_filled(receptor, result);
        }
        else if (proto_order.time_condition() == place_order_t::GFD)
        {
            if ((result.remain_volume() > 0 && result.target_px() > ask && ask > 0) || (result.remain_volume() < 0 && result.target_px() < bid && bid > 0))
            {
                PLOUTUS_LOGI("{} order id {} FILLED immediately contract {} volume {} target_px {} bid {} ask {}", k_log_tag, local_id_, contract, result.remain_volume(), result.target_px(), bid, ask);
                response_filled(receptor, result);
            }
            else
            {
                results_[local_id_] = result;
                receptors_[local_id_] = receptor;
            }
        }
    }
    else if (req.type == msg_t::ABT_ORD)
    {
        const cancel_order_t& cancel = *static_cast<const cancel_order_t*>(req.buf);
        response_cancel(cancel, receptor);
        results_.erase(cancel.local_id());
        receptors_.erase(cancel.local_id());
    }
}

// PUB_MKT：update_signal_md 刷新盘口 → 遍历 results_ 触价 FILLED。
// ACK_MKT：is_accept 时绑定 market_data_[contract]。
void td_pats_t::recv(const ploutus::protobuf::msg_t& msg)
{
    if(msg.type == msg_t::PUB_MKT)
    {
        PLOUTUS_LOGD("{} recv PUB_MKT", k_log_tag);

        if (msg.buf != nullptr)
        {
            auto& pb_md = *static_cast<const market_data_t*>(msg.buf);
            auto md_it = market_data_.find(pb_md.contract());
            if (md_it != market_data_.end()) update_signal_md(*md_it->second, pb_md);
        }

        for (auto it : market_data_)
        {
            auto md = it.second;
            auto contract = it.first;
            uint64_t md_time = md->timestamps.exchange;
            PLOUTUS_LOGD("{} timestamp {} contract {} {}@{} {}@{}", k_log_tag, nano_to_string(md_time), contract, md->bid[0].volume, md->bid[0].price, md->ask[0].volume, md->ask[0].price);
        }

        auto it = results_.begin();
        while (it != results_.end())
        {
            auto local_id = it->first;
            auto& result = it->second;
            auto contract = result.contract();

            double ask_px = market_data_[contract]->ask[0].price;
            double bid_px = market_data_[contract]->bid[0].price;
            int64_t ask_volume = market_data_[contract]->ask[0].volume;
            int64_t bid_volume = market_data_[contract]->bid[0].volume;

            if ((result.remain_volume() > 0 && result.target_px() >= ask_px && ask_volume > 0) || (result.remain_volume() < 0 && result.target_px() <= bid_px && bid_volume > 0))
            {
                PLOUTUS_LOGI("{} order id {} FILLED contract {} volume {} target_px {} bid {} ask {}", k_log_tag, local_id, contract, result.remain_volume(), result.target_px(), bid_px, ask_px);
                auto receptor_it = receptors_.find(local_id);
                if (receptor_it != receptors_.end() && receptor_it->second)
                {
                    response_filled(receptor_it->second, result);
                }
                else
                {
                    PLOUTUS_LOGW("{} recv: local_id {} has no receptor, skipping", k_log_tag, local_id);
                }
            }

            if (result.done())
            {
                it = results_.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
    else if (msg.type == msg_t::ACK_MKT)
    {
        auto md = static_cast<ploutus::types::market_data_t*>(msg.buf);
        if (md->is_accept)
        {
            PLOUTUS_LOGI("{} subscribed market data {}", k_log_tag, md->contract);
            market_data_[md->contract] = md;
        }
        else
        {
            PLOUTUS_LOGI("{} subscribe market data {} failed", k_log_tag, md->contract);
        }
    }
}

// 全成 FILLED 回报并入队 orders_；本版本不支持部分成交。
void td_pats_t::response_filled(std::shared_ptr<receptor_i> receptor, order_result_t& result)
{
    result.set_status(order_result_t::FILLED);
    result.set_volume(result.remain_volume());
    result.set_cancel(0);
    result.set_cancel_volume(0);
    result.set_filled_volume(result.remain_volume());
    result.set_remain_volume(0);
    result.set_avg_filled_px(result.target_px());
    result.set_price(result.target_px());
    result.set_done(true);

    filled_order_[result.contract()] += 1;
    filled_qty_[result.contract()] += std::abs(result.filled_volume());
    orders_.push(std::make_shared<order_t>(order_t{result, receptor}));
}

// 从 results_ 取在途单构造 CANCEL 回报并入队 orders_。
void td_pats_t::response_cancel(const cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor)
{
    auto it = results_.find(cancel.local_id());
    if (it == results_.end())
    {
        PLOUTUS_LOGW("{} response_cancel: local_id {} not found in results_", k_log_tag, cancel.local_id());
        order_result_t reject;
        reject.set_status(order_result_t::REJECT);
        reject.set_local_id(cancel.local_id());
        reject.set_done(true);
        reject.set_reason(order_result_t::NO_ERROR);
        orders_.push(std::make_shared<order_t>(order_t{reject, receptor}));
        return;
    }
    order_result_t result = it->second;
    result.set_status(order_result_t::CANCEL);
    result.set_volume(0);
    result.set_cancel(result.remain_volume());
    result.set_cancel_volume(result.remain_volume());
    result.set_remain_volume(0);
    result.set_done(true);

    orders_.push(std::make_shared<order_t>(order_t{result, receptor}));
}

// 填充 NEW 字段推送 receptor，并将 ACCEPT 副本入队 orders_（process_orders 异步推送）。
void td_pats_t::response_ack(const place_order_t& proto_order, std::shared_ptr<receptor_i> receptor, order_result_t& result)
{
    result.set_status(order_result_t::NEW);
    result.set_time_condition(proto_order.time_condition());
    result.set_contract(proto_order.contract());
    result.set_direction(proto_order.direction());
    result.set_exchange_id("td_pats_t");
    result.set_price(NAN);
    result.set_volume(0);
    result.set_cancel(0);
    result.set_filled_volume(0);
    result.set_cancel_volume(0);
    result.set_avg_filled_px(NAN);
    result.set_target_px(proto_order.price());
    result.set_target_vo(proto_order.volume());
    
    result.set_local_id(local_id_);
    result.set_timestamp(proto_order.timestamp());
    result.set_remain_volume(proto_order.volume());
    result.set_done(false);

    msg_t rsp = { msg_t::ORD_STS, &result};
    receptor->recv(rsp);

    order_result_t ack_result = result;
    ack_result.set_status(order_result_t::ACCEPT);
    orders_.push(std::make_shared<order_t>(order_t{ack_result, receptor}));
}

// FIFO 弹出 orders_ 逐单推送 ORD_STS 至各单 receptor。
void td_pats_t::process_orders()
{
    while (!orders_.empty())
    {
        auto order = orders_.front();
        orders_.pop();
        auto& result = order->result;
        auto& receptor = order->receptor;
        msg_t rsp= {msg_t::ORD_STS, &result};
        receptor->recv(rsp);
    }
}        

