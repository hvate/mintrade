/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_snapshot.cpp — Ts 启动快照：init_query 依次查询持仓 → 资金 → 挂单，失败或超时重查。
 * 挂单快照用于自成交检查，并驱动重启接管（recover_from_snapshot）。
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
} // namespace

void trade_server_t::arm_snapshot_retry(const std::chrono::steady_clock::duration delay)
{
    // 只在工作线程调用；run() 在同一线程读取，无需额外同步
    snapshot_retry_armed_ = true;
    next_snapshot_retry_ = std::chrono::steady_clock::now() + delay;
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
    snapshot_retry_armed_ = awaiting_open_orders_snapshot_ && snapshot_retry_armed_;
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

    if (capital_snapshot_applied_)
    {
        return;
    }

    if (capital.has_succeed() && !capital.succeed())
    {
        return;
    }
    capital_snapshot_applied_ = true;
    ledger_->apply_capital_snapshot(capital);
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
    snapshot_retry_armed_ = awaiting_position_snapshot_ && snapshot_retry_armed_;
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
