/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge_t 实现 — 汇总各策略 position_monitor 的盈亏，回放主循环 run 由子类实现。
 */

#include "bridge_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/trade/server/trade_server_t.h"

#include <exception>

using namespace ploutus::bridge;
using ploutus::exchange::td_sim_i;
using ploutus::trade::trade_server_t;

bridge_t::bridge_t(std::shared_ptr<ploutus::exchange::td_sim_i> td)
  : td_(td)
{
}

bridge_t::~bridge_t()
{
    try
    {
        shutdown();
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("[bridge] shutdown in destructor failed error={}", error.what());
    }
}

void bridge_t::shutdown()
{
    for (const auto& strat : strats_)
    {
        strat->shutdown();
    }

    for (const auto& ts : trade_servers_)
    {
        ts->shutdown();
    }
}

std::shared_ptr<trade_server_t> bridge_t::new_trade_server()
{
    auto ts = trade_server_t::new_trade_server(td_, true);
    trade_servers_.push_back(ts);
    return ts;
}

double bridge_t::get_total_pnl()
{
    double pnl = 0.0;
    for (auto s : strats_)
    {
        pnl += s->get_pnl();
    }
    return pnl;
}

uint64_t bridge_t::get_lastupdate()
{
    uint64_t last = 0L;
    for (auto s : strats_)
    {
        if (s->get_lastupdate() > last) last = s->get_lastupdate();
    }
    return last;
}

int bridge_t::get_rejected_order()
{
    return td_->get_rejected_order();
}

int bridge_t::get_filled_order()
{
    return td_->get_filled_order();
}

int bridge_t::get_cancel_qty()
{
    return td_->get_cancel_qty();
}

int bridge_t::get_filled_qty()
{
    return td_->get_filled_qty();
}

