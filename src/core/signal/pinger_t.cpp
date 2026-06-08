/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "pinger_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::signal;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;


static const char * const _LOG = "[SignalPinger]";

pinger_t::pinger_t(const std::shared_ptr<receptor_i>& receptor)
    : need_ping_(false),
      op_count_(0),
      receptor_(receptor)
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
        receptor_->recv(msg_t{msg_t::PUB_SIG, nullptr});
    }
}

