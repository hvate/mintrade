/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author, Ping Xu
 */

#include "subscriber_t.h"
#include "../../log/logger_t.h"
#include "../../protobuf/msg_t.h"
#include "protobuf/subscription_t.pb.h"
#include "protobuf/signal_t.pb.h"
#include "../../i/sender_i.h"
#include "../../i/receptor_i.h"

using namespace ploutus::pricer::strategy;
using std::shared_ptr;
using std::string;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::log::logger_t;

subscriber_t::subscriber_t(
    shared_ptr<sender_i> signal_server):
    signal_server_(signal_server)
{
}

subscriber_t::~subscriber_t()
{
}

void subscriber_t::subscribe_symbol(
    const std::string & symbol,
    std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    signal_server_.lock()->send(mkt_msg, receptor);
}

void subscriber_t::subscribe_signal(
    const std::string & signal,
    std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    subscription_signal_t sub_signal;
    sub_signal.mutable_subscription()->set_name(signal);
    sub_signal.set_is_local(true);
    msg_t sig_msg = {msg_t::SUB_SIG, &sub_signal};
    signal_server_.lock()->send(sig_msg, receptor);
}

void subscriber_t::unsubscribe_symbol(
    std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = {msg_t::UNS_SYM, &uns};
    signal_server_.lock()->send(msg, receptor);
}

void subscriber_t::unsubscribe_signal(
   std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = {msg_t::UNS_SIG, &uns};
    signal_server_.lock()->send(msg, receptor);
}

void subscriber_t::unsubscribe_all(
    std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = {msg_t::UNS_SYM, &uns};
    signal_server_.lock()->send(msg, receptor);

    msg.type = msg_t::UNS_SIG;
    signal_server_.lock()->send(msg, receptor);
}
