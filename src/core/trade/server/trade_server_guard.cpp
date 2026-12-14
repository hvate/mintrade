/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_guard.cpp — Ts 账户级关卡的入口：停止 / 恢复交易、撤全部挂单、撤单计数；Ts 的告警出口。
 * 准入检查在 admit_order（规则链之后），亏损熔断在资金回报 on_capital_report 里，判断逻辑都在 account_guard_t。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"

#include <vector>

using namespace ploutus::trade;
using namespace ploutus::protobuf;

namespace
{
    const char* k_log_tag = "[trade_server]";
} // namespace

void trade_server_t::halt_trading(const std::string& reason)
{
    post([this, reason]
    {
        if (!guard_.halt(reason))
        {
            PLOUTUS_LOGW("{} trading already halted, cancel live orders again reason={} first_reason={}",
                k_log_tag, reason, guard_.halt_reason());
        }
        on_trading_halted();
    });
}

void trade_server_t::resume_trading()
{
    post([this]
    {
        const std::string reason = guard_.halt_reason();
        if (guard_.resume())
        {
            PLOUTUS_LOGW("{} trading resumed halt_reason={}", k_log_tag, reason);
            alert(monitor::severity_t::info, "trading_resumed", "trading resumed, halt_reason=" + reason);
            return;
        }
        PLOUTUS_LOGI("{} resume_trading ignored, trading is not halted", k_log_tag);
    });
}

account_guard_t::status_t trade_server_t::account_status()
{
    return call_on_worker([this] { return guard_.status(); });
}

void trade_server_t::on_trading_halted()
{
    // 先收集单号：柜台可能在 send 里同步回报，回报会改 orders_
    std::vector<uint64_t> ids;
    ids.reserve(orders_.size());
    for (const auto& entry : orders_)
    {
        ids.push_back(entry.first);
    }

    size_t sent = 0;
    size_t deferred = 0;
    for (const auto id : ids)
    {
        const auto context = orders_.find(id);
        if (context == orders_.end() || context->second.cancel_in_flight) continue;

        cancel_order_t cancel;
        cancel.set_local_id(id);
        if (!context->second.ready_to_cancel)
        {
            // 柜台还没给撤单所需的编号：等 ACCEPT 到了再撤，和策略的撤单一样
            context->second.deferred_cancel = cancel;
            ++deferred;
            continue;
        }

        send_cancel(id, cancel, context->second);
        ++sent;
    }

    PLOUTUS_LOGE("{} trading halted, only close orders are accepted until resume_trading cancels_sent={} "
        "cancels_deferred={} reason={}", k_log_tag, sent, deferred, guard_.halt_reason());
    alert(monitor::severity_t::critical, "trading_halted", fmt::format("trading halted, only close orders accepted reason={} "
        "cancels_sent={} cancels_deferred={}", guard_.halt_reason(), sent, deferred));
}

void trade_server_t::set_alert_source(const std::string& source)
{
    post([this, source]
    {
        alert_source_ = source.empty() ? std::string("ts") : source;
        alert_source_set_ = true;
    });
}

void trade_server_t::alert(const monitor::severity_t severity, const char* code, std::string message)
{
    monitor::raise_alert(severity, alert_source_, code, std::move(message));
}

void trade_server_t::note_cancel_sent(const uint64_t ts_id, const std::string& contract)
{
    guard_.count_cancel(contract);
    if (journal_) journal_->record_cancel(ts_id);
}
