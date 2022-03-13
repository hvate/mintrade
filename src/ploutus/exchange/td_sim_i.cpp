/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved.
 */
#include "td_sim_i.h"
#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

using namespace ploutus::exchange;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_signal_t;


td_sim_i::td_sim_i(std::shared_ptr<sender_i> md_server)
    : md_server_(md_server)
{
}

td_sim_i::~td_sim_i()
{
}

void td_sim_i::subscribe(const std::string & symbol)
{
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    md_server_.lock()->send(mkt_msg, shared_from_this());
}

void td_sim_i::unsubscribe()
{
    unsubscription_t uns;
    msg_t msg = {msg_t::UNS_SYM, &uns};
    md_server_.lock()->send(msg, shared_from_this());
}

void td_sim_i::reset_stat(const std::string & contract)
{
    rejected_order_[contract] = 0;
    filled_order_[contract] = 0;
    cancel_qty_[contract] = 0;
    filled_qty_[contract] = 0;
}


int64_t td_sim_i::get_rejected_order()
{
    int64_t ret = 0;
    for (const auto &it : rejected_order_)
    {
        ret += it.second;
    }
    return ret;
}

int64_t td_sim_i::get_filled_order()
{
    int64_t ret= 0;
    for (const auto &it : filled_order_)
    {
        ret += it.second;
    }
    return ret;
}

int64_t td_sim_i::get_cancel_qty()
{
    int64_t ret= 0;
    for (const auto &it : cancel_qty_)
    {
        ret += it.second;
    }
    return ret;
}

int64_t td_sim_i::get_filled_qty()
{
    int64_t ret= 0;
    for (const auto &it : filled_qty_)
    {
        ret += it.second;
    }
    return ret;
}
