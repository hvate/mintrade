/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_snapshot.cpp — Ts 启动快照：init_query 依次查询持仓 → 资金 → 挂单，失败或超时重查。
 * 挂单快照用于自成交检查，并驱动重启接管（recover_from_snapshot）。
 * 启动资金查询应答之后，按 risk.conf capital_check_seconds 定时再查资金，与柜台对账（order_ledger_t::check_capital）。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"

#include <chrono>

using namespace ploutus::trade;
using namespace ploutus::trade::detail;
using namespace ploutus::protobuf;
using ploutus::i::receptor_i;

namespace
{
    const char* k_log_tag = "[trade_server]";

    // 初始持仓查询：发出后多久无应答即重发；查询失败后多久重发
    constexpr std::chrono::seconds kSnapshotResponseTimeout{10};
    constexpr std::chrono::seconds kSnapshotFailureRetry{5};
    // 挂单快照最多查询次数：不支持挂单查询的柜台不会无限重试
    constexpr int kOpenOrdersMaxAttempts = 3;

    // actor 定时任务名
    const char* const kSnapshotRetryTimer = "snapshot_retry";
    const char* const kCapitalCheckTimer = "capital_check";
} // namespace

void trade_server_t::arm_snapshot_retry(const std::chrono::steady_clock::duration delay)
{
    actor_.schedule(kSnapshotRetryTimer, std::chrono::steady_clock::now() + delay, [this] { retry_snapshots(); });
}

void trade_server_t::retry_snapshots()
{
    if (awaiting_position_snapshot_)
    {
        PLOUTUS_LOGW("{} position snapshot not ready, query again", k_log_tag);
        request_initial_position_snapshot();
        return;
    }

    if (awaiting_open_orders_snapshot_)
    {
        PLOUTUS_LOGW("{} open orders snapshot not ready, query again", k_log_tag);
        request_open_orders_snapshot();
    }
}

void trade_server_t::init_query()
{
    post([this]
    {
        awaiting_open_orders_snapshot_ = true;
        query_open_orders_after_capital_ = true;
        open_orders_attempts_ = 0;
        request_initial_position_snapshot();
    });
}

void trade_server_t::on_position_report(const query_position_t& position)
{
    if (position_snapshot_applied_)
    {
        return;
    }

    if (position.has_succeed() && !position.succeed())
    {
        if (awaiting_position_snapshot_)
        {
            PLOUTUS_LOGW("{} position query failed, retry in {}s", k_log_tag, kSnapshotFailureRetry.count());
            arm_snapshot_retry(kSnapshotFailureRetry);
        }

        if (query_capital_after_position_)
        {
            query_capital_after_position_ = false;
            request_capital_snapshot();
        }
        return;
    }
    position_snapshot_applied_ = true;
    ledger_->apply_position_snapshot(position);
    awaiting_position_snapshot_ = false;
    // 重试定时器与挂单快照共用：挂单快照还在等时保留
    if (!awaiting_open_orders_snapshot_)
    {
        actor_.cancel(kSnapshotRetryTimer);
    }

    if (query_capital_after_position_)
    {
        query_capital_after_position_ = false;
        request_capital_snapshot();
    }
}

void trade_server_t::on_capital_report(const query_customercapital_t& capital)
{
    if (query_open_orders_after_capital_)
    {
        query_open_orders_after_capital_ = false;
        request_open_orders_snapshot();
    }

    if (!capital_reported_)
    {
        capital_reported_ = true;
        schedule_capital_check();
    }

    const bool failed = capital.has_succeed() && !capital.succeed();
    if (!failed && guard_.on_capital(capital))
    {
        on_trading_halted();
    }

    if (!capital_snapshot_applied_)
    {
        // 启动资金快照还没用上（查询失败或尚未查询）：这一份当快照用，定时查询的应答也一样
        if (!failed)
        {
            capital_snapshot_applied_ = true;
            ledger_->apply_capital_snapshot(capital);
        }
        return;
    }

    if (failed)
    {
        PLOUTUS_LOGW("{}[capital_check] capital query failed, wait for the next check", k_log_tag);
        return;
    }
    ledger_->check_capital(capital);
}

void trade_server_t::schedule_capital_check()
{
    const int seconds = ledger_->capital_check_seconds();
    if (!capital_reported_ || seconds <= 0)
    {
        actor_.cancel(kCapitalCheckTimer);
        return;
    }
    actor_.schedule(kCapitalCheckTimer, std::chrono::steady_clock::now() + std::chrono::seconds(seconds),
        [this] { run_capital_check(); });
}

void trade_server_t::run_capital_check()
{
    PLOUTUS_LOGD("{}[capital_check] query capital", k_log_tag);
    request_capital_snapshot();
    schedule_capital_check();
}

void trade_server_t::request_open_orders_snapshot()
{
    if (!awaiting_open_orders_snapshot_)
    {
        return;
    }

    if (open_orders_attempts_ >= kOpenOrdersMaxAttempts)
    {
        awaiting_open_orders_snapshot_ = false;
        PLOUTUS_LOGE("{} open orders snapshot unavailable after {} attempts, "
            "self-trade check misses orders placed before start", k_log_tag, open_orders_attempts_);
        recover_from_snapshot(nullptr);
        return;
    }
    ++open_orders_attempts_;

    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::PLACEORDER);

    arm_snapshot_retry(kSnapshotResponseTimeout);
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_adapter_->send(msg, snapshot_receptor_);
}

void trade_server_t::on_open_orders_report(const query_placeorder_t& orders)
{
    if (!awaiting_open_orders_snapshot_)
    {
        return;
    }

    if (orders.has_succeed() && !orders.succeed())
    {
        PLOUTUS_LOGW("{} open orders query failed, retry in {}s", k_log_tag, kSnapshotFailureRetry.count());
        arm_snapshot_retry(kSnapshotFailureRetry);
        return;
    }

    awaiting_open_orders_snapshot_ = false;
    if (!awaiting_position_snapshot_)
    {
        actor_.cancel(kSnapshotRetryTimer);
    }
    for (const auto& info : orders.info())
    {
        ledger_->apply_external_order(info.contract(), info.exchange_id(), info.target_px(),
            info.remain_volume(), info.done(), true);
    }
    recover_from_snapshot(&orders);
    PLOUTUS_LOGI("{} open orders snapshot applied rows={} live_external={}", k_log_tag, orders.info_size(),
        ledger_->live_external_order_count());
}

void trade_server_t::request_initial_position_snapshot()
{
    position_snapshot_applied_ = false;
    capital_snapshot_applied_ = false;
    awaiting_position_snapshot_ = true;
    query_capital_after_position_ = true;

    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);

    // 先布置超时重发：柜台未登录或无应答时，send 可能同步回失败，失败分支会改为更短的重试间隔
    arm_snapshot_retry(kSnapshotResponseTimeout);
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_adapter_->send(msg, snapshot_receptor_);
}

void trade_server_t::request_capital_snapshot()
{
    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::CUSTOMERCAPITAL);

    msg_t msg = { msg_t::QUE_ORD, &query };
    td_adapter_->send(msg, snapshot_receptor_);
}
