/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved
 */

#include "td_market_t.h"
#include "../time/calendar_time_t.h"
#include "../log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "../utils/symbol_parser_t.h"

#include <iostream>
#include <algorithm>
#include <cmath>

using namespace ploutus::exchange;
using ploutus::log::logger_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::place_order_t;
using ploutus::i::receptor_i;
using ploutus::os::ifstream;
using ploutus::utils::symbol_parser_t;

using std::shared_ptr;
using std::make_shared;
using std::string;
using std::queue;

static const char * const _LOG = "[td_market_t]: ";

td_market_t::td_market_t(
    std::shared_ptr<ploutus::i::sender_i> md_server,
    double slippage_in_tick):
    td_sim_i(md_server),
    slippage_in_tick_(slippage_in_tick)
{
}

td_market_t::~td_market_t()
{
}

void td_market_t::recv(const ploutus::protobuf::msg_t & msg)
{
    if(msg.type==msg_t::PUB_MKT)
    {
        logger_t::verbose("{} recv PUB_MKT", _LOG);
    }
    else if (msg.type==msg_t::ACK_MKT)
    {
        logger_t::verbose("{} recv ACK_MKT", _LOG);
    }
}
    
bool td_market_t::reset()
{
    for (const auto &it : filled_order_)
    {
        logger_t::verbose("{} reset stat for contract {}",
                          _LOG, it.first);
        reset_stat(it.first);
    }
    return false;
}

void td_market_t::send(msg_t & req, shared_ptr<receptor_i> receptor)
{
    assert(req.type==msg_t::PLC_ORD);
    const place_order_t & proto_order
        = *static_cast<const place_order_t *>(req.buf);

    string contract = proto_order.contract();
    double ticksize;
    if (slippage_in_tick_ == 0)
    {
        // symbol map is not a must if slippage is 0
        ticksize = 0.0;
    }
    else
    {
        if (ticksize_map_.find(contract)==ticksize_map_.end())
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
    orders_.push(shared_ptr<order_t>(new order_t
                {ticksize,
                proto_order.price(),
                proto_order.volume(),
                result,
                receptor}));
}

void td_market_t::process_orders()
{
    while (!orders_.empty())
    {
        auto order = orders_.front();
        orders_.pop();

        auto ticksize = order->ticksize;
        auto price = order->price;
        auto volume = order->volume;
        auto & result = order->result;
        auto & receptor = order->receptor;
        auto contract = result.contract();


        msg_t rsp = {msg_t::ORD_STS, &result};
        result.set_status(order_result_t::ACCEPT);
        receptor->recv(rsp);

        double filled_price = price +
            (volume > 0 ? slippage_in_tick_*ticksize : - slippage_in_tick_*ticksize);
        result.set_status(order_result_t::FILLED);
        result.set_volume(volume);
        result.set_cancel(0);
        result.set_filled_volume(volume);
        result.set_cancel_volume(0);
        result.set_remain_volume(0);
        result.set_price(filled_price);
        result.set_avg_filled_px(filled_price);

        if (filled_order_.find(contract) == filled_order_.end())
        {
            reset_stat(contract);
        }
        filled_order_[contract] += 1;
        filled_qty_[contract] += abs(result.filled_volume());
        logger_t::verbose("{} order FILLED {} CANCEL {} REMAIN {} "
                "target_price {} filled_price {} ",
                _LOG, result.filled_volume(), result.cancel_volume(), result.remain_volume(),
                price, result.price());

        result.set_done(true);
        receptor->recv(rsp);
    }
}

void td_market_t::response_ack(
    const place_order_t & proto_order,
    shared_ptr<receptor_i> receptor,
    order_result_t & result)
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

