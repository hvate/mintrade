/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regressionv3_t 实现 — bridge 回放 v3 入口：组装 Ts/Ss/core 并 run 至结束。
 */

#include "regression_v3_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/trade/server/trade_server_t.h"

#include <exception>

using namespace ploutus::bridge;
using ploutus::i::sender_i;
using ploutus::exchange::td_sim_i;
using ploutus::trade::trade_server_t;

regressionv3_t::regressionv3_t(const std::string& strategy_name, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td, std::shared_ptr<ploutus::i::sender_i> ss)
  : trade_server_(trade_server_t::new_trade_server(td, true)),
    core_(core_t::new_strategy(strategy_name, tradingday, trade_server_, ss)),
    td_(td)
{
    PLOUTUS_LOGD("[regression_v3] bridge regression_v3 load strategy {}", strategy_name);
    core_->start();
}

regressionv3_t::~regressionv3_t()
{
    try
    {
        shutdown();
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("[regression_v3] shutdown in destructor failed error={}", error.what());
    }
}

void regressionv3_t::shutdown()
{
    core_->shutdown();
    trade_server_->shutdown();
}

double regressionv3_t::get_total_pnl()
{
    return core_->get_pnl();
}

uint64_t regressionv3_t::get_lastupdate()
{
    return core_->get_lastupdate();
}

int regressionv3_t::get_rejected_order()
{
    return td_->get_rejected_order();
}

int regressionv3_t::get_filled_order()
{
    return td_->get_filled_order();
}

int regressionv3_t::get_cancel_qty()
{
    return td_->get_cancel_qty();
}

int regressionv3_t::get_filled_qty()
{
    return td_->get_filled_qty();
}

double regressionv3_t::get_slippage()
{
    return core_->get_slippage();
}

