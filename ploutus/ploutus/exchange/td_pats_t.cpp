/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved
 */

#include "td_pats_t.h"
#include "../time/calendar_time_t.h"
#include "../time/utils.h"
#include "../log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "../signal/market_data_t.h"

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
using ploutus::protobuf::cancel_order_t;
using ploutus::i::receptor_i;
using ploutus::time::nano_to_string;

using std::shared_ptr;
using std::string;

static const char * const _LOG = "[td_pats_t]: ";

td_pats_t::td_pats_t(std::shared_ptr<ploutus::i::sender_i> md_server):
    td_sim_i(md_server),
    local_id_(0)
{
}

td_pats_t::~td_pats_t()
{
}

bool td_pats_t::reset()
{
    for (const auto &it : filled_order_)
    {
        logger_t::verbose("{} reset stat for contract {}",
                          _LOG, it.first);
        reset_stat(it.first);
    }
    return false;
}

void td_pats_t::send(msg_t & req, shared_ptr<receptor_i> receptor)
{
    if (req.type==msg_t::PLC_ORD)
    {
        const place_order_t & proto_order
            = *static_cast<const place_order_t *>(req.buf);
        assert(market_data_.find(proto_order.contract())!=market_data_.end());

        local_id_++;
        order_result_t new_result;
        response_ack(proto_order, receptor, new_result);
        std::string contract = proto_order.contract();
        order_result_t result = new_result;
        double bid = market_data_[contract]->bid[0].price;
        double ask = market_data_[contract]->ask[0].price;
        if (proto_order.time_condition()==place_order_t::IOC)
        {
            result.set_target_px(result.remain_volume()>0 ? ask:bid);
            logger_t::info("{} order id {} IOC FILLED immediately "
                           "contract {} volume {} target_px {} "
                           "bid {} ask {}",
                           _LOG, local_id_, contract,
                           result.remain_volume(), result.target_px(),
                           bid, ask);
            response_filled(receptor, result);
        }
        else if (proto_order.time_condition()==place_order_t::GFD)
        {
            if ((result.remain_volume()>0 && result.target_px() > ask && ask>0)
                || (result.remain_volume()<0 && result.target_px() < bid && bid>0))
            {
                logger_t::info("{} order id {} FILLED immediately "
                               "contract {} volume {} target_px {} "
                               "bid {} ask {}",
                               _LOG, local_id_, contract,
                               result.remain_volume(), result.target_px(),
                               bid, ask);
                response_filled(receptor, result);
            }
            else
            {
                results_[local_id_] = result;
                receptors_[local_id_] = receptor;
            }
        }
    }
    else if (req.type==msg_t::ABT_ORD)
    {
        const cancel_order_t & cancel
            = *static_cast<const cancel_order_t *>(req.buf);

        response_cancel(cancel, receptor);
        results_.erase(cancel.local_id());
    }

}

void td_pats_t::recv(const ploutus::protobuf::msg_t & msg)
{
    if(msg.type==msg_t::PUB_MKT)
    {
        logger_t::verbose("{} recv PUB_MKT", _LOG);

        // debug
        for (auto it : market_data_)
        {
            auto contract = it.first;
            auto md = it.second;
            uint64_t md_time = md->timestamps.exchange;
            
            logger_t::verbose("{} timestamp {} contract {} {}@{} {}@{}",
                              _LOG, nano_to_string(md_time), contract,
                              md->bid[0].volume, md->bid[0].price,
                              md->ask[0].volume, md->ask[0].price);
        }
        
        auto it = results_.begin();
        while (it != results_.end())
        {
            auto local_id = it->first;
            auto result = it->second;
            auto contract = result.contract();

            double ask_px = market_data_[contract]->ask[0].price;
            double bid_px = market_data_[contract]->bid[0].price;
            int64_t ask_volume = market_data_[contract]->ask[0].volume;
            int64_t bid_volume = market_data_[contract]->bid[0].volume;
            

            if ((result.remain_volume()>0 && result.target_px() >= ask_px && ask_volume>0)
                || (result.remain_volume()<0 && result.target_px() <= bid_px && bid_volume>0))
            {
                logger_t::info("{} order id {} FILLED "
                               "contract {} volume {} target_px {} "
                               "bid {} ask {}",
                               _LOG, local_id, contract,
                               result.remain_volume(), result.target_px(),
                               bid_px, ask_px);
                response_filled(receptors_[local_id], result);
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
    else if (msg.type==msg_t::ACK_MKT)
    {
        auto md = static_cast<ploutus::signal::market_data_t *>(msg.buf);
        if (md->is_accept)
        {
            logger_t::info("{} subscribed market data {}", _LOG, md->contract);
            market_data_[md->contract] = md;
        }
        else
        {
            logger_t::info("{} subscribe market data {} failed", _LOG, md->contract);
        }
    }
}


//we don't consider partial filled in this version
void td_pats_t::response_filled(
    shared_ptr<receptor_i> receptor,
    order_result_t & result)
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
    filled_qty_[result.contract()] += abs(result.filled_volume());
    
    orders_.push(shared_ptr<order_t>(new order_t{result, receptor}));
}

void td_pats_t::response_cancel(
    const cancel_order_t & cancel,
    shared_ptr<receptor_i> receptor)
{
    order_result_t result = results_[cancel.local_id()];
    result.set_status(order_result_t::CANCEL);
    result.set_volume(0);
    result.set_cancel(result.remain_volume());
    result.set_cancel_volume(result.remain_volume());
    result.set_remain_volume(0);
    result.set_done(true);

    orders_.push(shared_ptr<order_t>(new order_t{result, receptor}));
}

void td_pats_t::response_ack(
    const place_order_t & proto_order,
    shared_ptr<receptor_i> receptor,
    order_result_t & result)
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
    orders_.push(shared_ptr<order_t>(new order_t{ack_result, receptor}));
}

void td_pats_t::process_orders()
{
    while (!orders_.empty())
    {
        auto order = orders_.front();
        orders_.pop();
        auto & result = order->result;
        auto & receptor = order->receptor;
        msg_t rsp= {msg_t::ORD_STS, &result};
        receptor->recv(rsp);
    }
}        

