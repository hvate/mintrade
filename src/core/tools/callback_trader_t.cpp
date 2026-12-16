/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_trader_t 实现 — 组装下单、批量下单、撤单、查询请求，回报与查询结果按类型序列化后回调；kill 之后不再回调。
 */

#include "callback_trader_t.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::pricer;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::td_session_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::query_placeorder_t;
using ploutus::protobuf::batch_place_order_t;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_customercapital_t;

callback_trader_t::callback_trader_t(std::shared_ptr<sender_i> trader, void (*callback)(uint32_t, const char*, size_t))
  : trader_(trader),
    callback_(callback)
{
}

callback_trader_t::~callback_trader_t()
{
}

void callback_trader_t::kill()
{
    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
    callback_ = nullptr;
}

void callback_trader_t::recv(const msg_t& msg)
{
    std::shared_lock<std::shared_timed_mutex> lock(mutex_);
    auto cb = callback_; 
    if (!cb)
    {
        PLOUTUS_LOGW("[callback_trader] callback null");
        return;
    }

    std::string data;
    switch (msg.type)
    {
        case msg_t::ORD_STS:
            static_cast<const order_result_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::POS_STS:
            static_cast<const query_position_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::DEPTH_STS:
            static_cast<const query_depth_result*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::PLCORD_STS:
            static_cast<const query_placeorder_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::INSTR_STS:
            static_cast<const query_instrument_result*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::COMIS_STS:
            static_cast<const query_commission_result*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::CUSCAP_STS:
            static_cast<const query_customercapital_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::TD_SESSION:
            static_cast<const td_session_t*>(msg.buf)->SerializeToString(&data);
            break;

        default:
            PLOUTUS_UNREACHABLE("callback_trader_t::recv: unexpected msg type {}", msg.type);
    }
    lock.unlock();
    std::invoke(cb, msg.type, data.c_str(), data.size());
}

static void _fill_order(
        place_order_t& order,
        const std::string& contract,
        double price,
        int64_t volume,
        place_order_t_direction_t direction,
        place_order_t_time_condition_t time_condition,
        place_order_t_operation_type_t operation_type,
        int logical_id = -1)
{
    order.set_contract(contract);
    order.set_timestamp(calendar_time_t::local_time().nano_since_epoch());
    order.set_price(price);
    order.set_volume(volume);
    order.set_direction(direction);
    order.set_time_condition(time_condition);
    order.set_operation_type(operation_type);
    order.set_logical_id(logical_id);
}

void callback_trader_t::place_order(
    const std::string& contract,
    double price,
    int64_t volume,
    place_order_t_direction_t direction,
    place_order_t_time_condition_t time_condition,
    place_order_t_operation_type_t type,
    int logical_id)
{
    place_order_t order;
    _fill_order(
        order,
        contract,
        price,
        volume,
        direction,
        time_condition,
        type,
        logical_id);

    msg_t msg = { msg_t::PLC_ORD, &order };
    trader_->send(msg, shared_from_this());
}

void callback_trader_t::batch_place_order(
    int n,
    const char* contract_list[],
    double* price_list,
    int64_t* volume_list,
    place_order_t_direction_t* direction_list,
    place_order_t_time_condition_t* time_condition_list,
    place_order_t_operation_type_t* type_list,
    int32_t* logical_id_list)
{
    batch_place_order_t order_list;
    order_list.set_order_count(n);
    for (int i = 0; i < n; ++i) 
    {
        auto order = order_list.add_order_list();
        _fill_order(
            *order,
            *(contract_list + i),
            *(price_list + i),
            *(volume_list + i),
            *(direction_list + i),
            *(time_condition_list + i),
            *(type_list + i),
            *(logical_id_list + i));
    }

    msg_t msg = { msg_t::BAT_PLC_ORD, &order_list };
    trader_->send(msg, shared_from_this());
}

void callback_trader_t::cancel_order(uint64_t local_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    trader_->send(msg, shared_from_this());
}

void callback_trader_t::cancel_order(const std::string& exch_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(-1);
    cancel.set_exchange_id(exch_id);
    msg_t msg = { msg_t::EXT_ABT, &cancel };
    trader_->send(msg, shared_from_this());
}

void callback_trader_t::query_order(const std::string& query_str, const int kind)
{
    query_order_t order;
    order.set_contract(query_str);
    order.set_kind(query_order_t::type_t(kind));
    msg_t msg = { msg_t::QUE_ORD, &order };
    trader_->send(msg, shared_from_this());
}

