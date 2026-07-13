/*
 * 2026 Hvate
 * All rights reserved.
 *
 * subscriber_t 实现 — 策略向 Ss 订阅/退订行情与信号。
 *
 * SUB_SYM → msg_t::SUB_SYM；SUB_SIG → SUB_SIG；unsubscribe_* → UNS_SYM/UNS_SIG。
 * regression_t 继承本类，init 时 subscribe_symbol/signal。
 */

#include "subscriber_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"

using namespace ploutus::pricer::strategy;

using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_signal_t;

subscriber_t::subscriber_t(std::shared_ptr<sender_i> signal_server)
    : signal_server_(signal_server)
{
}

subscriber_t::~subscriber_t()
{
}

void subscriber_t::subscribe_symbol(const std::string& symbol, std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = { msg_t::SUB_SYM, &sub_mkt };
    auto ss = signal_server_.lock();
    if (!ss)
    {
        return;
    }
    ss->send(mkt_msg, receptor);
}

void subscriber_t::subscribe_signal(const std::string& signal, std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    subscription_signal_t sub_signal;
    sub_signal.mutable_subscription()->set_name(signal);
    sub_signal.set_is_local(true);
    msg_t sig_msg = { msg_t::SUB_SIG, &sub_signal };
    auto ss = signal_server_.lock();
    if (!ss)
    {
        return;
    }
    ss->send(sig_msg, receptor);
}

void subscriber_t::unsubscribe_symbol(std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_SYM, &uns };
    auto ss = signal_server_.lock();
    if (!ss)
    {
        return;
    }
    ss->send(msg, receptor);
}

void subscriber_t::unsubscribe_signal(std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_SIG, &uns };
    auto ss = signal_server_.lock();
    if (!ss)
    {
        return;
    }
    ss->send(msg, receptor);
}

void subscriber_t::unsubscribe_all(std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_SYM, &uns };
    auto ss = signal_server_.lock();
    if (!ss)
    {
        return;
    }
    ss->send(msg, receptor);
    msg.type = msg_t::UNS_SIG;
    ss->send(msg, receptor);
}
