/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */

#include "regressionv3_t.h"
#include "../i/sender_i.h"
#include "../time/calendar_time_t.h"
#include "../trade/trade_server_t.h"
#include <cmath>

#include "../log/logger_t.h"

using namespace ploutus::bridge;
using ploutus::time::calendar_time_t;
using ploutus::exchange::td_sim_i;
using ploutus::i::sender_i;
using ploutus::trade::trade_server_t;
using std::string;

using ploutus::log::logger_t;

regressionv3_t::regressionv3_t(
    const std::string & strategy_name,
    const std::string & tradingday,
    std::shared_ptr<ploutus::exchange::td_sim_i> td,
    std::shared_ptr<ploutus::i::sender_i> ss):
    td_(td),
    core_(core_t::new_strategy(
                strategy_name,
                tradingday, 
                trade_server_t::new_trade_server(td, true),
                ss))
{
    logger_t::verbose("bridge regression_v3 load strategy {} ", strategy_name);
    core_->start();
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
