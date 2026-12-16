/*
 * 2026 Hvate
 * All rights reserved.
 *
 * merger_t 实现 — 批结束时将合并后的 signal_ 一次性 recv 给下游 receptor（放锁后交付）。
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
            if (auto receptor = receptor_.lock()) receptor->recv(msg);
        }
        return;

        case msg_t::PUB_SIG:
        {
            auto& sig = *reinterpret_cast<const signal_t*>(msg.buf);
            std::lock_guard<std::mutex> lock(mutex_);
            // 批外的 PUB_SIG 没人 flush，不收（calc 只在 map_reducer 分发的批里发 PUB_SIG）
            if (!merging_count_) return;

            // 同 tick 的因子链到 signal_.more 上，批结束一起下发
            cur_signal_ = cur_signal_ ? cur_signal_->mutable_more() : &signal_;
            *cur_signal_ = sig;
        }
        return;

        default:
            PLOUTUS_LOGW("{} recv unexpected msg type {}", k_log_tag, static_cast<int>(msg.type));
            return;
    }
}

void merger_t::start()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (merging_count_++) return;

    cur_signal_ = nullptr;
}

void merger_t::stop()
{
    signal_t merged;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (merging_count_ == 0)
        {
            PLOUTUS_LOGW("{} stop() without matching start()", k_log_tag);
            return;
        }

        if (--merging_count_ || !cur_signal_) return;

        // 换出整条链再放锁交付：策略在 PUB_SIG 回调里再订阅、退订，不会撞上这把锁
        merged.Swap(&signal_);
        cur_signal_ = nullptr;
    }

    if (auto receptor = receptor_.lock())
    {
        receptor->recv(msg_t{ msg_t::PUB_SIG, &merged });
    }
}
