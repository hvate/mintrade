/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */

#include "td_rander_t.h"
#include "src/ploutus/log/logger_t.h"
#include "src/ploutus/protobuf/order_t.pb.h"
#include "src/ploutus/time/calendar_time_t.h"

#include <math.h>
#include <string>

using namespace ploutus::exchange;
using ploutus::log::logger_t;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

namespace
{
    unsigned int _gen_non_zero_seed(unsigned int seed)
    {
        if (seed > 0)
        {
            return seed;
        }

        std::random_device rd;
        do
        {
            seed = rd();
        } while(seed == 0);
        logger_t::info("The random seed for random td is {}", seed);
        return seed;
    }
}

td_rander_t::td_rander_t(unsigned int seed, double pass)
    : engine_(_gen_non_zero_seed(seed)), dist_(0, 1), pass_(pass)
{
}

td_rander_t::~td_rander_t()
{
}

void td_rander_t::send(msg_t & req, std::shared_ptr<receptor_i> receptor)
{
    if (req.type == msg_t::ABT_ORD || req.type == msg_t::QUE_ORD ) 
    {
        return;
    }

    assert(req.type == msg_t::PLC_ORD);
    const place_order_t & proto_order = *static_cast<const place_order_t *>(req.buf);
    order_result_t result;
    result.set_status(order_result_t::NEW);
    result.set_contract(proto_order.contract());
    result.set_direction(proto_order.direction());
    result.set_logical_id(proto_order.logical_id());
    result.set_remain_volume(proto_order.volume());
    result.set_cancel_volume(0);
    result.set_filled_volume(0);
    result.set_target_px(proto_order.price());
    result.set_target_vo(0);
    result.set_time_condition(proto_order.time_condition());

    auto id = calendar_time_t::local_time().nano_since_epoch();
    logger_t::verbose("[td_rander] set_id {}", id);
                      
    result.set_timestamp(id);
    result.set_exchange_id("sim trader");
    result.set_local_id(id);
    result.set_done(false);
    msg_t rsp = { msg_t::ORD_STS, &result};
    receptor->recv(rsp);
    bool to_reject = false;
    bool to_cancel = false;
    if (dist_(engine_) >= pass_)
    {
        to_cancel = true;
    }

    if (!to_reject)
    {
        result.set_exchange_id(std::to_string(result.local_id()));
        result.set_status(order_result_t::ACCEPT);
    }
    else
    {
        result.set_status(order_result_t::REJECT);
        result.set_done(true);
    }
    receptor->recv(rsp);

    if (result.done())
    {
        return;
    }
    else if (!to_cancel)
    {
        result.set_status(order_result_t::FILLED);
        result.set_volume(proto_order.volume());
        result.set_price(proto_order.price());
        result.set_filled_volume(result.volume());
        result.set_remain_volume(0);
    }
    else
    {
        result.set_cancel(proto_order.volume());
        result.set_cancel_volume(result.cancel());
        result.set_remain_volume(0);
        result.set_status(order_result_t::CANCEL);
    }
    result.set_done(true);
    receptor->recv(rsp);
}

