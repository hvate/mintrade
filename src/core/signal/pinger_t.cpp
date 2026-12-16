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

static const char* const k_log_tag = "[signal_pinger]";

pinger_t::pinger_t(const std::shared_ptr<receptor_i>& receptor)
  : need_ping_(false), op_count_(0), receptor_(receptor)
{
}

pinger_t::~pinger_t()
{
}

void pinger_t::start()
{
    op_count_.fetch_add(1, std::memory_order_relaxed);
}

void pinger_t::bingo()
{
    need_ping_.store(true, std::memory_order_relaxed);
}

void pinger_t::stop()
{
    // 原子地检查 op_count_ 是否 > 0，若是则减 1；若已为 0 则不操作，防止下溢
    uint32_t expected = op_count_.load(std::memory_order_relaxed);
    while (expected > 0)
    {
        if (op_count_.compare_exchange_weak(expected, expected - 1, std::memory_order_acq_rel, std::memory_order_relaxed)) break;  // 成功; excepted 保持减1之前的旧值
        // CAS 失败，expected 已被 reload，继续重试
    }

    if (expected == 0)
    {
        // op_count_ 已经是 0，说明 start/stop 配对失衡
        PLOUTUS_LOGW("[signal_pinger] stop() called with op_count_ already 0");
        return;
    }

    if (expected > 1)
    {
         // 减 1 后仍 > 0，说明还有其他操作在进行，不需要 ping
        return;
    }

    bool expected_ping = true;
    if (need_ping_.compare_exchange_strong(expected_ping, false, std::memory_order_acq_rel, std::memory_order_relaxed))
    {
        msg_t ack = { msg_t::PUB_SIG, nullptr };
        if (auto receptor = receptor_.lock()) receptor->recv(ack);
    }
}

