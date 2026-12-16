/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_pricer_t 实现 — 行情订阅、下单、撤单、查询请求的组装，以及行情、回报、查询结果、柜台连接状态的序列化回调。
 */

#include "callback_pricer_t.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::pricer;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::td_session_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::money_transfer_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_placeorder_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::batch_place_order_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_customercapital_t;

callback_pricer_t::callback_pricer_t(std::shared_ptr<sender_i> market, std::shared_ptr<sender_i> trader, void (*callback)(uint32_t, const char*, size_t))
  : callback_(callback),
    market_(market),
    trader_(trader)
{
}

callback_pricer_t::~callback_pricer_t()
{
}

void callback_pricer_t::kill()
{
    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
    callback_ = nullptr;
}

void callback_pricer_t::recv(const msg_t& msg)
{
    std::shared_lock<std::shared_timed_mutex> lock(mutex_);
    auto cb = callback_;
    if (!cb) return;

    std::string data;
    switch (msg.type)
    {
        case msg_t::PUB_MKT:
            static_cast<const market_data_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::ORD_STS:
            static_cast<const order_result_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::POS_STS:
            static_cast<const query_position_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::PLCORD_STS:
            static_cast<const query_placeorder_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::DEPTH_STS:
            static_cast<const query_depth_result*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::ACK_MKT:
            static_cast<const subscription_result_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::CUSCAP_STS:
            static_cast<const query_customercapital_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::AKU_MKT:
            static_cast<const unsubscription_result_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::INSTR_STS:
            static_cast<const query_instrument_result*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::COMIS_STS:
            static_cast<const query_commission_result*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::TD_SESSION:
            static_cast<const td_session_t*>(msg.buf)->SerializeToString(&data);
            break;

        default:
            PLOUTUS_UNREACHABLE("callback_pricer_t::recv: unexpected msg type {}", msg.type);
            break;
    }
    lock.unlock();
    std::invoke(cb, msg.type, data.c_str(), data.size());
}

void callback_pricer_t::subscribe(const std::string& contract, int data_type)
{
    auto market = market_.lock();
    if (!market) return;
    subscription_t subscription;
    subscription.set_name(contract);
    subscription.set_data_type(data_type);
    PLOUTUS_LOGD("[callback_pricer] subscribe contract={}", contract);
    msg_t msg = { msg_t::SUB_MKT, &subscription };
    market->send(msg, shared_from_this());
}

void callback_pricer_t::unsubscribe()
{
    auto market = market_.lock();
    if (!market) return;
    unsubscription_t unsubscription; 
    msg_t msg = { msg_t::UNS_MKT, &unsubscription };
    market->send(msg, shared_from_this());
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
    order.set_price(price);
    order.set_volume(volume);
    order.set_contract(contract);
    order.set_direction(direction);
    order.set_time_condition(time_condition);
    order.set_operation_type(operation_type);
    order.set_timestamp(calendar_time_t::local_time().nano_since_epoch());

    if (logical_id >= 0) order.set_logical_id(logical_id);
}

void callback_pricer_t::place_order(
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

void callback_pricer_t::batch_place_order(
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

void callback_pricer_t::cancel_order(uint64_t local_id, const std::string& exchange_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    trader_->send(msg, shared_from_this());
}

void callback_pricer_t::query_order(const std::string& query_str, const int kind)
{
    query_order_t order;
    order.set_contract(query_str);
    order.set_kind(query_order_t::type_t(kind));
    msg_t msg = { msg_t::QUE_ORD, &order };
    trader_->send(msg, shared_from_this());
}

void callback_pricer_t::money_transfer(const std::string& currency_kind, const std::string& account, const double amount, const bool is_trans_in)
{
    money_transfer_t money_trans_order; 
    money_trans_order.set_amount(amount);
    money_trans_order.set_account(account);
    money_trans_order.set_currency(currency_kind);
    money_trans_order.set_is_trans_in(is_trans_in);

    msg_t msg = { msg_t::MONEY_TRANS_ORD, &money_trans_order };
    trader_->send(msg, shared_from_this());
}

