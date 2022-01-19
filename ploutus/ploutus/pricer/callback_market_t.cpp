/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#include "protobuf/subscription_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "../time/calendar_time_t.h"
#include "callback_market_t.h"
#include <fstream>
#include "../log/logger_t.h"

using namespace ploutus::pricer;
using ploutus::protobuf::msg_t;
using ploutus::i::sender_i;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::protobuf::market_data_t;
using ploutus::time::calendar_time_t;
using std::string;
using std::shared_ptr;
using std::shared_lock;
using std::unique_lock;
using std::shared_timed_mutex;
using ploutus::log::logger_t;

callback_market_t::callback_market_t(
        shared_ptr<sender_i> market,
        void (*callback)(uint32_t, const char*, size_t)):
    market_(market),
    callback_(callback)
{
}

callback_market_t::~callback_market_t()
{
}

void callback_market_t::kill()
{
    unique_lock<shared_timed_mutex> lock(mutex_);
    callback_ = nullptr;
}

void callback_market_t::recv(const msg_t & msg)
{
    shared_lock<shared_timed_mutex> lock(mutex_);
    if (!callback_)
    {
        return;
    }
    string data;
    switch (msg.type)
    {
        case msg_t::ACK_MKT:
            static_cast<const subscription_result_t*>(msg.buf)->SerializeToString(&data);
            break;
        case msg_t::PUB_MKT:
            static_cast<const market_data_t*>(msg.buf)->SerializeToString(&data);
            break;
        case msg_t::AKU_MKT:
            static_cast<const unsubscription_result_t*>(msg.buf)->SerializeToString(&data);
            break;
        default:
            assert(false);
            break;
    }
    callback_(msg.type, data.c_str(), data.size());
}

void callback_market_t::subscribe(const std::string & contract, int data_type)
{
    auto market = market_.lock();
    if (!market)
    {
        logger_t::erro("[callback_market_t] Null market");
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
        return;
    }
    unsubscription_t unsubscription; 
    msg_t msg = { msg_t::UNS_MKT, &unsubscription };
    market->send(msg, shared_from_this());
}

