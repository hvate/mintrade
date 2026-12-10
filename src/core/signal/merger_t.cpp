/*
 * 2026 Hvate
 * All rights reserved.
 *
 * merger_t 实现 — 批结束时将合并后的 signal_ 一次性 recv 给下游 receptor。
 */

#include "merger_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::signal;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;

static const char* const k_log_tag = "[signal_merger]";

merger_t::merger_t(const std::shared_ptr<receptor_i>& receptor)
  : merging_count_(0), cur_signal_(&signal_), receptor_(receptor)
{
}

merger_t::~merger_t()
{
}

void merger_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:
        {
            if (auto receptor = receptor_.lock())
            {
                receptor->recv(msg);
            }
        }
        return;

        case msg_t::PUB_SIG:
        {
            auto& sig = *reinterpret_cast<const signal_t*>(msg.buf);
            std::unique_lock<std::mutex> lock(mutex_);
            // merging_count_>0 时把同 tick 因子链到 signal_.more 而非立即下发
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
            PLOUTUS_LOGW("[signal_merger] recv unexpected type msg {}", k_log_tag);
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

    if (auto receptor = receptor_.lock())
    {
        receptor->recv(msg_t{ msg_t::PUB_SIG, &signal_ });
    }
}

