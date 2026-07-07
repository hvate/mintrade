/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_rander_t 实现 — Ts 压测 synthetic Td（即时 NEW→ACCEPT→FILLED/CANCEL）。
 *
 * 链路：Ts PLC_ORD → send → 三次 ORD_STS 推送（NEW / ACCEPT / 终态）。
 * uniform(0,1)>=pass_ 时终态为 CANCEL，否则 FILLED；seed 非零可复现序列。
 * 详见 td_rander_t.h 与 exchange/README.md §td_rander_t。
 */

#include "td_rander_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::exchange;

using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

namespace
{
    /** seed==0 时用 random_device 生成非零 seed，保证 default_random_engine 合法初始化。 */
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
        PLOUTUS_LOGI("The random seed for random td is {}", seed);
        return seed;
    }
} // namespace

td_rander_t::td_rander_t(unsigned int seed, double pass)
    : pass_(pass), engine_(_gen_non_zero_seed(seed)), dist_(0, 1)
{
}

td_rander_t::~td_rander_t()
{
}

/**
 * PLC_ORD：构造 order_result_t → NEW → ACCEPT → FILLED 或 CANCEL。
 * ABT_ORD/QUE_ORD 忽略；assert 要求 type 为 PLC_ORD。
 */
void td_rander_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    if (req.type == msg_t::ABT_ORD || req.type == msg_t::QUE_ORD ) 
    {
        return;
    }

    assert(req.type == msg_t::PLC_ORD);
    const place_order_t& proto_order = *static_cast<const place_order_t*>(req.buf);
    order_result_t result;
    result.set_status(order_result_t::NEW);
    result.set_contract(proto_order.contract());
    result.set_direction(proto_order.direction());
    result.set_logical_id(proto_order.logical_id());
    result.set_remain_volume(proto_order.volume());
    result.set_target_vo(0);
    result.set_cancel_volume(0);
    result.set_filled_volume(0);
    result.set_target_px(proto_order.price());
    result.set_time_condition(proto_order.time_condition());

    auto id = calendar_time_t::local_time().nano_since_epoch();
    PLOUTUS_LOGD("[td_rander] set_id {}", id);
                      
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
        result.set_status(order_result_t::ACCEPT);
        result.set_exchange_id(std::to_string(result.local_id()));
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
        result.set_price(proto_order.price());
        result.set_volume(proto_order.volume());
        result.set_filled_volume(result.volume());
        result.set_status(order_result_t::FILLED);
        result.set_remain_volume(0);
    }
    else
    {
        result.set_remain_volume(0);
        result.set_cancel(proto_order.volume());
        result.set_cancel_volume(result.cancel());
        result.set_status(order_result_t::CANCEL);
    }

    result.set_done(true);
    receptor->recv(rsp);
}

