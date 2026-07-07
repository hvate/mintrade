/*
 * 2026 Hvate
 * All rights reserved.
 *
 * pinger_t 实现 — stop() 触发 receptor 收一条刷新消息，配合 cacher 下发最新缓存。
 */

#include "pinger_t.h"
#include "ploutus/log/logger_t.h"

using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using namespace ploutus::signal;

static const char* const _LOG = "[SignalPinger]";

pinger_t::pinger_t(const std::shared_ptr<receptor_i>& receptor)
    : need_ping_(false), op_count_(0), receptor_(receptor)
{
}

pinger_t::~pinger_t()
{
}

void pinger_t::start()
{
    if (op_count_++)
    {
        return;
    }
}

void pinger_t::bingo()
{
    need_ping_ = true;
}

void pinger_t::stop()
{
    if (--op_count_)
    {
        return;
    }

    bool expected = true;
    if (need_ping_.compare_exchange_strong(expected, false))
    {
        msg_t ack = {msg_t::PUB_SIG, nullptr };
        receptor_->recv(ack);
    }
}

