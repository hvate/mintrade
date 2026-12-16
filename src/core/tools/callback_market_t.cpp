/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_market_t 实现 — 订阅、退订请求与回报的序列化转发；kill 之后不再回调。
 */

#include "callback_market_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::pricer;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;

callback_market_t::callback_market_t(std::shared_ptr<sender_i> market, void (*callback)(uint32_t, const char*, size_t))
  : market_(market), callback_(callback)
{
}

callback_market_t::~callback_market_t()
{
}

void callback_market_t::kill()
{
    std::unique_lock<std::shared_timed_mutex> lock(mutex_);
    callback_ = nullptr;
}

void callback_market_t::recv(const msg_t& msg)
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

        case msg_t::ACK_MKT:
            static_cast<const subscription_result_t*>(msg.buf)->SerializeToString(&data);
            break;

        case msg_t::AKU_MKT:
            static_cast<const unsubscription_result_t*>(msg.buf)->SerializeToString(&data);
            break;

        default:
            PLOUTUS_UNREACHABLE("callback_market_t::recv: unexpected msg type {}", msg.type);
    }
    lock.unlock();
    std::invoke(cb, msg.type, data.c_str(), data.size());
}

void callback_market_t::subscribe(const std::string& contract, int data_type)
{
    auto market = market_.lock();
    if (!market)
    {
        PLOUTUS_LOGD("[callback_market] Null market");
        return;
    }

    subscription_t subscription; 
    subscription.set_name(contract);
    subscription.set_data_type(data_type);
    msg_t msg = { msg_t::SUB_MKT, &subscription };
    market->send(msg, shared_from_this());
}

void callback_market_t::unsubscribe()
{
    auto market = market_.lock();
    if (!market)
    {
        PLOUTUS_LOGD("[callback_market] Null market");
        return;
    }
    unsubscription_t unsubscription; 
    msg_t msg = {msg_t::UNS_MKT, &unsubscription};
    market->send(msg, shared_from_this());
}

