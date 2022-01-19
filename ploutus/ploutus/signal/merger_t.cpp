/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#include "merger_t.h"

#include "../../log/logger_t.h"

using namespace ploutus::signal;
using ploutus::protobuf::signal_t;
using ploutus::protobuf::msg_t;
using ploutus::log::logger_t;
using ploutus::i::receptor_i;

using std::unique_lock;
using std::mutex;
using std::shared_ptr;

static const char * const _LOG = "[SignalMerger]";

merger_t::merger_t(const shared_ptr<receptor_i> & receptor):
    receptor_(receptor),
    cur_signal_(&signal_),
    merging_count_(0)
{
}

merger_t::~merger_t()
{
}

void merger_t::recv(const msg_t & msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:
            receptor_->recv(msg);
            return;
        case msg_t::PUB_SIG:
            {
                auto & sig = *reinterpret_cast<const signal_t*>(msg.buf);
                unique_lock<mutex> lock(mutex_);
                if (merging_count_)
                {
                    if (cur_signal_)
                    {
                        cur_signal_ = cur_signal_->mutable_more();
                    }
                    else
                    {
                        cur_signal_ = &signal_;
                    }
                    *cur_signal_ = sig;
                }
            }
            return;
        default:
            logger_t::warn("recv unexpected type msg {}", _LOG);
            return;
    }
}

void merger_t::start()
{
    unique_lock<mutex> lock(mutex_);
    if (merging_count_++)
    {
        return;
    }
    cur_signal_ = nullptr;
}

void merger_t::stop()
{
    unique_lock<mutex> lock(mutex_);
    if (--merging_count_)
    {
        return;
    }
    if (!cur_signal_)
    {
        return;
    }
    receptor_->recv(msg_t{msg_t::PUB_SIG, &signal_});
}

