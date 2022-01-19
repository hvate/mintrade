/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#include "pinger_t.h"

#include "../../log/logger_t.h"

using namespace ploutus::signal;
using ploutus::protobuf::msg_t;
using ploutus::i::receptor_i;
using ploutus::log::logger_t;

using std::shared_ptr;

static const char * const _LOG = "[SignalPinger]";

pinger_t::pinger_t(const shared_ptr<receptor_i> & receptor):
    receptor_(receptor),
    op_count_(0),
    need_ping_(false)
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

