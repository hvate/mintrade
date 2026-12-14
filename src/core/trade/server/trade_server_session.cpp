/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_session.cpp — Ts 对柜台连接状态的处理：断线期间拒新单，重新登录后核对挂单，记下登录给的交易日，状态转给策略。
 * 柜台不实现 td_session_source_i 时 Ts 一直视为已登录，行为和以前一样。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"
#include "ploutus/interface/order_recovery_i.h"

#include <vector>

using namespace ploutus::trade;
using namespace ploutus::protobuf;
using ploutus::i::receptor_i;

namespace
{
    const char* k_log_tag = "[trade_server]";
} // namespace

td_session_t::state_t trade_server_t::td_session_state()
{
    return call_on_worker([this] { return td_state_; });
}

void trade_server_t::on_session_report(const td_session_t& session)
{
    // Td 先登录、Ts 后挂上时第一份就是 LOGGED_IN，状态没变也要记下交易日
    if (session.state() == td_session_t::LOGGED_IN && !session.trading_day().empty()) on_trading_day(session.trading_day());

    const auto previous = td_state_;
    if (session.state() == previous) return;

    td_state_ = session.state();
    if (td_state_ == td_session_t::LOGGED_IN)
    {
        PLOUTUS_LOGW("{} Td logged in, new orders accepted again previous={} live_orders={}", k_log_tag,
            td_session_t::state_t_Name(previous), orders_.size());
        alert(monitor::severity_t::info, "td_logged_in", fmt::format("Td logged in, new orders accepted again previous={} live_orders={}",
            td_session_t::state_t_Name(previous), orders_.size()));
        reconcile_after_login();
    }
    else
    {
        PLOUTUS_LOGE("{} Td not logged in, new orders rejected until login state={} code={} live_orders={} message={}",
            k_log_tag, td_session_t::state_t_Name(td_state_), session.code(), orders_.size(), session.message());
        alert(monitor::severity_t::critical, "td_disconnected", fmt::format("Td not logged in, new orders rejected state={} code={} "
            "live_orders={} message={}", td_session_t::state_t_Name(td_state_), session.code(), orders_.size(), session.message()));
    }
    notify_session_listeners(session);
}

void trade_server_t::reconcile_after_login()
{
    // CTP 私有流按断点续传（RESUME）订阅，断线期间的委托 / 成交回报重连后会补推。
    // 在挂的单仍逐笔向柜台查一遍兜底（只对实现了 order_recovery_i 的柜台，目前是 CTP），走发单结果未知的核对轮询
    size_t queued = 0;
    if (dynamic_cast<i::order_recovery_i*>(td_adapter_.get()) != nullptr)
    {
        for (const auto& entry : orders_)
        {
            // 接管的旧单由挂单快照核对，不走这里
            if (adopted_orders_.count(entry.first) == 0
                && pending_requests_.emplace(entry.first, pending_request_t::place).second)
            {
                ++queued;
            }
        }
    }

    if (queued != 0) arm_reconciliation(std::chrono::steady_clock::now(), true);

    // 资金也再查一次：对账、亏损熔断都看它
    if (capital_reported_) request_capital_snapshot();
    PLOUTUS_LOGI("{} reconcile after login orders_to_query={} capital_query={}", k_log_tag, queued, capital_reported_);
}

void trade_server_t::remember_session_listener(const std::shared_ptr<receptor_i>& receptor)
{
    if (!receptor) return;

    auto& slot = session_listeners_[receptor.get()];
    if (slot.expired()) slot = receptor;
}

void trade_server_t::notify_session_listeners(const td_session_t& session)
{
    // 先取出活着的接收方：recv 里可能再投命令，但不会同步改这张表
    std::vector<std::shared_ptr<receptor_i>> listeners;
    for (auto it = session_listeners_.begin(); it != session_listeners_.end();)
    {
        auto receptor = it->second.lock();
        if (!receptor)
        {
            it = session_listeners_.erase(it);
            continue;
        }
        listeners.push_back(std::move(receptor));
        ++it;
    }

    td_session_t copy = session;
    for (const auto& receptor : listeners)
    {
        msg_t msg = { msg_t::TD_SESSION, &copy };
        receptor->recv(msg);
    }
}
