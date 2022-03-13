/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#include "merger_t.h"
#include "src/ploutus/log/logger_t.h"

using namespace ploutus::signal;
using ploutus::log::logger_t;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;


static const char * const _LOG = "[SignalMerger]";

merger_t::merger_t(const std::shared_ptr<receptor_i> & receptor)
    : receptor_(receptor),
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
        {
            receptor_->recv(msg);
        }
        return;

        case msg_t::PUB_SIG:
        {
            auto & sig = *reinterpret_cast<const signal_t*>(msg.buf);
            std::unique_lock<std::mutex> lock(mutex_);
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
    std::unique_lock<std::mutex> lock(mutex_);
    if (merging_count_++)
    {
        return;
    }
    cur_signal_ = nullptr;
}

void merger_t::stop()
{
    std::unique_lock<std::mutex> lock(mutex_);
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

