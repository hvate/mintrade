/*
 * 2026 Hvate
 * All rights reserved.
 *
 * DAILY_PLAIN 模式（daily_mode_t）— 日频 score 驱动调仓。
 *
 * 链路：PUB_MKT → daily_plain_md_logic → exec_time(14:59:55) 触发 daily_plain_trading_logic
 *   → daily_plain_calc_score（ma5/volume/bar 合成 score）→ smart_market_order。
 * 持仓中按 high/low 触发 stop_loss；不依赖 PUB_SIG 实时信号。
 * 配置见 init_daily_param；成交回报（on_result）记录入场 / 出场价。
 */

#include "pricer_modes.h"
#include "../regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"
#include "../signal_logic.h"

using ploutus::time::str2nano;
using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;
using ploutus::time::nano_in_day;
using ploutus::time::nano_to_string;
using ploutus::time::clock_nano_to_string;

void daily_mode_t::init_daily_param(const std::string& strategy, daily_param_t& param)
{
    strategy_parser_t::require_param(strategy, "ma5");
    strategy_parser_t::require_param(strategy, "mr_ratio");
    strategy_parser_t::require_param(strategy, "ma_ratio");
    strategy_parser_t::require_param(strategy, "volume_prev1");
    strategy_parser_t::require_param(strategy, "volume_prev2");
    strategy_parser_t::require_param(strategy, "volume_ratio");
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "low_take");
    strategy_parser_t::require_param(strategy, "capital");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "px_enter");
    strategy_parser_t::require_param(strategy, "pos");
    strategy_parser_t::require_param(strategy, "fund_bias");

    param.ma5 = strategy_parser_t::get_double_param(strategy, "ma5");
    param.ma_ratio = strategy_parser_t::get_double_param(strategy, "ma_ratio");
    param.mr_ratio = strategy_parser_t::get_double_param(strategy, "mr_ratio");
    param.volume_prev1 = strategy_parser_t::get_uint64_param(strategy, "volume_prev1");
    param.volume_prev2 = strategy_parser_t::get_uint64_param(strategy, "volume_prev2");
    param.volume_ratio = strategy_parser_t::get_double_param(strategy, "volume_ratio");
    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.low_take = strategy_parser_t::get_double_param(strategy, "low_take");
    param.capital = strategy_parser_t::get_double_param(strategy, "capital");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.px_enter = strategy_parser_t::get_double_param(strategy, "px_enter");
    param.px_exit = NAN;
    param.score = NAN;
    param.pos = strategy_parser_t::get_int_param(strategy, "pos");
    if (param.pos == 0)
    {
        param.stop_loss = NAN;
    }

    param.fund_bias = strategy_parser_t::get_int_param(strategy, "fund_bias");
    param.exec_time = str2nano("14:59:55");
    param.done = false;
}

/** 按 capital/multiplier/fund_bias 计算目标手数（日频仓位 sizing）。 */
static int64_t _get_target_qty(double px_enter, double capital, double multiplier, int64_t fund_bias, bool is_long)
{
    double size = std::floor((capital * 0.01) / (px_enter * 0.01 * multiplier));
    if (size * px_enter * multiplier < 0.65 * capital)
    {
        size = std::floor(capital * 0.015 / (px_enter * 0.01 * multiplier));
    }

    if ((fund_bias > 0 && is_long) || (fund_bias < 0 && !is_long))
    {
        size = std::abs(fund_bias) == 1 ? size * 1.2 : size * 1.5;
    }
    else if ((fund_bias < 0 && !is_long) || (fund_bias > 0 && is_long))
    {
        size = std::abs(fund_bias) == 1 ? size * 0.8 : size * 0.5;
    }

    if (size <= 0.3)
    {
        return 0;
    }
    else
    {
        return is_long ? std::max((int)size, 1) : -std::max((int)size, 1);
    }
}

/** PUB_MKT：stop_loss 监控 → exec_time 到达后一次性 daily_plain_trading_logic。 */
void daily_mode_t::daily_plain_md_logic()
{
    daily_param_t& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    double last_px = market_data_->lastprice;
    double px_low = market_data_->lowest_price;
    double px_high = market_data_->highest_price;
    uint64_t md_time = uint64_t(market_data_->timestamps.exchange);
    
    PLOUTUS_LOGD("{}[daily_plain_debug] exch_time {} md_time {} high {} low {} last {} done {} ex_in_day {} md_in_day {} is_day {}",
        tag_, nano_to_string(exch_time_), nano_to_string(md_time), px_high, px_low, last_px, param.done,
        nano_in_day(exch_time_), nano_in_day(param.exec_time), trading_hours_.is_day_session(exch_time_));
    
    if (std::isnan(px_high) || std::isnan(px_low))
    {
        PLOUTUS_LOGE("{}[daily_plain] cannot find high_px/low_px", tag_);
    }

    if (param.done)
    {
        return;
    }
    
    // stop loss short
    // if pos<0 and row['high']>=px_enter*(1+float(stop_loss)/100):
    if (param.pos < 0 && px_high >= param.stop_loss && px_high <= market_data_->max_price && px_high >= market_data_->min_price)
    {
        PLOUTUS_LOGW("{}[daily_plain] stop_loss_short px_pos {} px_enter {} px_high {} stop_loss {} ask {}",
            tag_, param.pos, param.px_enter, px_high, param.stop_loss, ask);
        order_handler_->smart_market_order(exch_time_, -param.pos);
        param.px_exit = ask;
        param.stop_loss = NAN; //avoid stop_loss again after open
        print_param(param);
    }
    // stop loss long
    // if pos>0 and row['low']<=px_enter*(1-float(stop_loss)/100):
    else if (param.pos > 0 && px_low <= param.stop_loss && px_low <= market_data_->max_price && px_low >= market_data_->min_price)
    {
        PLOUTUS_LOGW("{}[daily_plain] stop_loss_long px_pos {} px_enter {} px_low {} stop_loss {} bid {}",
            tag_, param.pos, param.px_enter, px_low, param.stop_loss, bid);
        order_handler_->smart_market_order(exch_time_, -param.pos);
        param.px_exit = bid;
        param.stop_loss = NAN; //avoid stop_loss again after open
        print_param(param);
    }

    if (nano_in_day(exch_time_) >= nano_in_day(param.exec_time) && trading_hours_.is_day_session(exch_time_))
    {
        PLOUTUS_LOGW("{}[daily_plain] md_time {} {} {}", tag_, nano_to_string(exch_time_),
            clock_nano_to_string(exch_time_), clock_nano_to_string(param.exec_time));
        daily_plain_trading_logic();
        param.done = true;
        print_param(param);
    }
}

/** score 与 take/low_take 比较：开仓/反向/flatten，输出 SUMMARY 日志。 */
void daily_mode_t::daily_plain_trading_logic()
{
    daily_param_t& param = mode_param_;
    PLOUTUS_LOGW("{}[daily_plain] before_calc_score pos {} score {}", tag_, param.pos, param.score);
    daily_plain_calc_score();

    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    int64_t trade_qty = 0;
    // open long or reverse long
    if (param.score > param.take && param.pos <= 0)
    {
        int64_t target_qty = _get_target_qty(ask, param.capital, symbol_.multiplier, param.fund_bias, true);
        trade_qty = target_qty > 0 ? target_qty-param.pos : 0;
    }
    // open short or reverse short
    else if (param.score < -param.take && param.pos >= 0)
    {
        int64_t target_qty = _get_target_qty(bid, param.capital, symbol_.multiplier, param.fund_bias, false);
        trade_qty = target_qty < 0 ? target_qty-param.pos : 0;
    }
    // flatten
    else if (((param.score < -param.low_take) && param.pos > 0) || (param.score > param.low_take && param.pos < 0))
    {
        trade_qty = -param.pos;
    }
    PLOUTUS_LOGW("{}[daily_plain] after_calc_score pos {} score {} bid {} ask {} "
        "capital {} multiplier {} fund_bias {} trade_qty {}",
        tag_, param.pos, param.score, bid, ask, param.capital, symbol_.multiplier, param.fund_bias, trade_qty);
    
    if (trade_qty != 0)
    {
        param.px_enter = (trade_qty > 0 ? ask : bid);
        param.stop_loss = NAN; //avoid stop_loss again after open
        order_handler_->smart_market_order(exch_time_, trade_qty);
    }
    // summary
    //date symbol contract fund_bias strategy_file pos px_enter stop_price initial_cap
    PLOUTUS_LOGW("{}[summary] {} {} {} {} {} {} {} {} {} {}",
        tag_, stat_.tradingday, symbol_.symbol, symbol_.contract, param.fund_bias, 
        stat_.strategy_name, param.pos+trade_qty, param.px_enter, param.px_exit, param.capital, param.score);
}

/** 从 md 字段计算 ma5_ratio、volume_ratio、bar，合成 param.score。 */
void daily_mode_t::daily_plain_calc_score()
{
    daily_param_t& param = mode_param_;
    uint64_t volume = market_data_->volume;
    double last_px = market_data_->lastprice;
    double px_open = market_data_->open_price;
    double px_low = market_data_->lowest_price;
    double px_high = market_data_->highest_price;

    if (std::isnan(px_open) || std::isnan(px_high) || std::isnan(px_low))
    {
        PLOUTUS_LOGE("{}[daily_plain] cannot find open_px", tag_);
    }

    double ma5_ratio1 = last_px/param.ma5 -1;
    double ma5_ratio = (ma5_ratio1 > 0 ? -std::log(ma5_ratio1)/10 : std::log(-ma5_ratio1)/10);

    PLOUTUS_LOGW("{}[daily_plain] before_calc_score last_px {} volume {} volume_prev1 {} volume_prev2 {} "
        "ma5 {} ma5_ratio1 {} ma5_ratio {} ma_ratio {} mr_ratio {} px_open {} px_high {} px_low {}",
        tag_, last_px, volume, param.volume_prev1, param.volume_prev2, param.ma5, ma5_ratio1, ma5_ratio, param.ma_ratio, param.mr_ratio, px_open, px_high, px_low);
    
    if (std::abs(ma5_ratio) < param.ma_ratio)
    {
        ma5_ratio = ma5_ratio/3;
    }

    //df_symbol['volume_ratio1']=(df_symbol['volume']+df_symbol['dvolume'])/df_symbol['volume_prev1']-1
    //df_symbol['volume_ratio2']=(df_symbol['volume_prev1']/df_symbol['volume_prev2']-1)*0.8
    //df_symbol['volume_ratio']=df_symbol['volume_ratio1']+df_symbol['volume_ratio2']
    double volume_ratio1 = (double)volume/(double)param.volume_prev1 - 1;
    double volume_ratio2 = ((double)param.volume_prev1 / (double)param.volume_prev2 -1) * 0.8;
    if ((volume_ratio1 + volume_ratio2) < param.volume_ratio)
    {
        param.volume_ratio = volume_ratio1+volume_ratio2;
    }
    
    double bar = (last_px/px_open-1)*2;
    if (bar >= 0.04)
    {
        bar = 0.04;
    } 
    else if (bar <= -0.04)
    {
        bar = -0.04;
    }

    if (bar < 0 && px_high/param.ma5 > (1+param.mr_ratio))
    {
        ma5_ratio = -0.2;
    }
    else if (bar > 0 && px_low/param.ma5 < 1-param.mr_ratio)
    {
        ma5_ratio = 0.2;
    }

    param.score = 0.0;
    if (ma5_ratio > 0)
    {
        param.score = ma5_ratio + param.volume_ratio + bar;
    }
    else if (ma5_ratio < 0)
    {
        param.score = ma5_ratio - param.volume_ratio + bar;
    }
    PLOUTUS_LOGW("{}[daily_plain] after_calc_score volume_ratio1 {} volume_ratio2 {} volume_ratio {} ma5_ratio1 {} ma5_ratio {} bar {} score {}",
        tag_, volume_ratio1, volume_ratio2, param.volume_ratio, ma5_ratio1, ma5_ratio, bar, param.score);
}

/** ORD_STS：更新 param.pos / px_enter / px_exit（日频状态持久化用）。 */
void daily_mode_t::on_result(int64_t filled_volume, double filled_price)
{
    daily_param_t& param = mode_param_;
    auto position = order_handler_->get_position();
    PLOUTUS_LOGW("{}[daily_plain] pos {} target_qty {} filled_qty {} filled_px {}", tag_, param.pos, position.theo_position, filled_volume, filled_price);

    param.pos += filled_volume;
    if (param.pos == 0)
    {
        param.px_exit = filled_price;
    }
    else
    {
        param.px_enter = filled_price;
    }

    print_param(param);
}

void daily_mode_t::print_param(const daily_param_t& param)
{
    PLOUTUS_LOGI("{}[daily_param] ma5 {} mr_ratio {} ma_ratio {} volume_prev1 {} volume_prev2 {} volume_ratio {} "
        "take {} low_take {} capital {} stop_loss {} px_enter {} score {} position {} fund_bias {} done {}",
        tag_, param.ma5, param.mr_ratio, param.ma_ratio,
        param.volume_prev1, param.volume_prev2, param.volume_ratio,
        param.take, param.low_take, param.capital, param.stop_loss,
        param.px_enter, param.score, param.pos, param.fund_bias, param.done);
}

void daily_mode_t::init(const std::string& strategy_name)
{
    // 不用信号回归
    stat_.use_signal = false;
    stat_.use_bigsig = false;
    init_daily_param(strategy_name, mode_param_);
}

void daily_mode_t::show_param()
{
    print_param(mode_param_);
}
