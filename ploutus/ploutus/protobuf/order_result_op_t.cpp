/*
 * Copyright 2018 Yan Yun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zhenyu Wu
 */

#include "order_result_op_t.h"

using namespace ploutus::protobuf;

static_assert(sizeof(order_result_t) == sizeof(order_result_op_t), "op must be the same size of result");

void order_result_op_t::init(
        const place_order_t & order,
        uint64_t local_id,
        uint64_t timestamp,
        const std::string & exchange_id)
{
    set_done(false);
    set_filled_volume(0);
    set_cancel_volume(0);
    set_avg_filled_px(0.0);
    set_target_px(order.price());
    set_target_vo(order.volume());
    set_contract(order.contract());
    set_remain_volume(order.volume());
    set_direction(order.direction());
    set_time_condition(order.time_condition());
    set_status(order_result_t::NEW);
    set_logical_id(order.logical_id());
    set_local_id(local_id);
    set_timestamp(timestamp);
    set_exchange_id(exchange_id);
}

void order_result_op_t::update_trade_status()
{
    set_status(order_result_t::PARTIAL);
    set_done(false);
    if (remain_volume() == 0)
    {
        set_done(true);
        if (filled_volume() == target_vo())
        {
            set_status(order_result_t::FILLED);
        }
        else if (cancel_volume() == target_vo())
        {
            set_status(order_result_t::CANCEL);
        }
    }
}

void order_result_op_t::update(double price, int64_t volume)
{
    set_price(price);
    set_volume(volume);
    set_cancel(0);
    auto total_price =
        avg_filled_px() * filled_volume()
        + price * volume;
    set_remain_volume(remain_volume() - volume);
    set_filled_volume(filled_volume() + volume);
    set_avg_filled_px(total_price / filled_volume());
    update_trade_status();
}

void order_result_op_t::cancel(int64_t volume)
{
    set_price(0.0);
    set_volume(0.0);
    set_cancel(volume);
    set_remain_volume(remain_volume() - volume);
    set_cancel_volume(cancel_volume() + volume);
    update_trade_status();
}

void order_result_op_t::force_done()
{
    if (!done())
    {
        cancel(remain_volume());
    }
}


