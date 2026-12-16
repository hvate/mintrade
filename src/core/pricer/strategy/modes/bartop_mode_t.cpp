/*
 * 2026 Hvate
 * All rights reserved.
 *
 * BAR_TOP 模式（bartop_mode_t）— 时间 bar 收束后 top 信号 + hl_ratio 开仓。
 *
 * 链路：PUB_MKT → update_bar_data → 新 bar 时 bartop_trading_logic（top 分位+前 bar HL 位置）
 *   → bar 内 bartop_check_limit（take_profit/stop_loss）；tick 间累积 sample_signals_。
 * bar_size 是策略级配置，由本模式的 init 读进 bar_size_。
 */

#include "pricer_modes.h"
#include "../regression_t.h"
#include "../signal_logic.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;
using ploutus::time::nano_to_string;

void bartop_mode_t::init_bartop_param(const std::string& strategy, bartop_param_t& param)
{
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "hl_ratio");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "top_size");
    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.hl_ratio = strategy_parser_t::get_double_param(strategy, "hl_ratio");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.top_size = strategy_parser_t::get_uint64_param(strategy, "top_size");
}

// PUB_MKT：聚合 bar；新 bar → trading_logic，bar 内 → 采样 + check_limit。
void bartop_mode_t::bartop_md_logic()
{
    uint64_t stime = trading_hours_.get_stime();
    bool has_new_bar = update_bar_data(bar_data_, stime, bar_size_, market_data_);
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;
    // 不满足交易条件（交易状态、时段、行情状态）时不做交易
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}",
            tag_, market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", tag_, nano_to_string(md_time));
            unsubscribe_all(feed_receptor());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}",
                tag_, market_data_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }

    if (position.theo_position != 0)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to theo pos {} last_order_time {}",
            tag_, market_data_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to last_order_time {}",
            tag_, market_data_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} md_timestamp {} signal_timestamp {}", tag_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));
    update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);

    if (has_new_bar)
    {
        bartop_trading_logic();
        sample_signals_.clear();
    }
    else
    {
        if (std::isnan(cmpl_signal.signal_value))
        {
            sample_signals_.push_back(0.0);
        }
        else
        {
            sample_signals_.push_back(cmpl_signal.signal_value);
        }

        bartop_check_limit();
    }
}

// bar 收盘：top_pos/top_neg 比值与 take、hl_ratio 联合决定 target_qty，smart_market 调仓。
void bartop_mode_t::bartop_trading_logic()
{
    auto position = order_handler_->get_position();
    auto& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    uint64_t md_time = market_data_->timestamps.exchange;

    param.prev_pos = 0.0;
    param.prev_neg = 0.0;
    std::sort(sample_signals_.begin(), sample_signals_.end());
    int64_t size = sample_signals_.size();
    if (size <= 50 * int64_t(param.top_size))
    {
        PLOUTUS_LOGE("{}[bartop_trading_logic] not enough sample signal size {} top_size {}", tag_, size, param.top_size);
        return;
    }
    PLOUTUS_LOGW("{}[bartop_trading_logic] md_time {} sample_size {} top_size {} max {} min {}",
        tag_, nano_to_string(md_time), size, param.top_size, sample_signals_.at(size-1), sample_signals_.at(0));
    
    for (uint64_t i = 0; i < param.top_size;i++)
    {
        param.prev_pos += sample_signals_.at(size-1-i);
        param.prev_neg += sample_signals_.at(i);
        PLOUTUS_LOGD("{}[bartop_open_logic] top {} pos {} neg {}", tag_, i+1, sample_signals_.at(size-1-i), sample_signals_.at(i)); 
    }

    param.prev_pos = param.prev_pos / double(param.top_size);
    param.prev_neg = param.prev_neg / double(param.top_size);

    int64_t current_qty = position.current_position;
    int64_t target_qty = 0;

    bool reverse_take = (param.take < 0);
    if (bar_data_.size() < 2) return;

    double hl_ratio = NAN;
    double mid_px = (bid + ask) / 2;
    double prev_low  = bar_data_.at(bar_data_.size()-2).low_px;
    double prev_high = bar_data_.at(bar_data_.size()-2).high_px;

    if (mid_px > prev_high)
    {
        hl_ratio = 1.0;
    }
    else if (mid_px < prev_low)
    {
        hl_ratio = 0.0;
    }
    else if (prev_high > prev_low)
    {
        hl_ratio = (mid_px - prev_low) / (prev_high - prev_low);
    }
            
    //long
    if(std::abs(param.prev_pos / param.prev_neg)-1 > std::abs(param.take))
    {
        if ((param.hl_ratio >= 0 && hl_ratio > param.hl_ratio) || (param.hl_ratio <= 0 && hl_ratio < std::abs(param.hl_ratio)))
        {
            target_qty = (reverse_take ? -stat_.size : stat_.size);
        }
    }
    //short
    else if (std::abs(param.prev_neg/param.prev_pos)-1 > std::abs(param.take))
    {
        if ((param.hl_ratio >= 0 && hl_ratio < param.hl_ratio) ||(param.hl_ratio <= 0 && hl_ratio > std::abs(param.hl_ratio)))
        {
            target_qty = (reverse_take ? stat_.size : -stat_.size);
        }
    }

    int64_t trade_qty = target_qty - current_qty;
    double trade_px = trade_qty > 0 ? ask : bid;
    if (trade_qty != 0)
    {
        PLOUTUS_LOGW("{}[bartop_open_logic] exch_time {} mid_px {} high_px {} low_px {} hl_ratio {} top_pos {} top_neg {} pos {}->{} px {}",
            tag_, nano_to_string(exch_time_), (bid+ask)/2, prev_high, prev_low, param.hl_ratio, param.prev_pos, param.prev_neg, current_qty, target_qty, trade_px);
        order_handler_->smart_market_order(exch_time_, trade_qty);
    }
    else
    {
        PLOUTUS_LOGW("{}[bartop_open_logic] exch_time {} mid_px {} high_px {} low_px {} hl_ratio {} top_pos {} top_neg {} pos {}->{} px {}",
            tag_, nano_to_string(exch_time_), (bid+ask)/2, prev_high, prev_low, param.hl_ratio, param.prev_pos, param.prev_neg, current_qty, current_qty, (bid+ask)/2);
    }
}

// bar 内持仓：theo_u_pnl 触 take_profit 或 stop_loss 时市价平仓。
void bartop_mode_t::bartop_check_limit()
{
    const auto& param = mode_param_;
    auto position = order_handler_->get_position();
    int64_t curr_pos = position.current_position;

    if (curr_pos == 0) return;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    double theo_u_pnl = position.theo_u_pnl;
    double stop_loss   =-abs(curr_pos) * symbol_.ticksize * symbol_.multiplier * param.stop_loss;
    double take_profit = abs(curr_pos) * symbol_.ticksize * symbol_.multiplier * param.take_profit;
        
    if (theo_u_pnl >= take_profit || theo_u_pnl <= stop_loss)
    {
        PLOUTUS_LOGW("{}[bartop_check_limit] exch_time {} theo_u_pnl {} take_profit {} stop_loss {} pos {}->{} px {}",
            tag_, nano_to_string(exch_time_), theo_u_pnl, take_profit, stop_loss, curr_pos, 0, curr_pos < 0 ? ask:bid);
        order_handler_->smart_market_order(exch_time_, -curr_pos);
    }
}

void bartop_mode_t::print_param(const bartop_param_t& param, uint64_t barsize)
{
    PLOUTUS_LOGI("{}[bartop_param] barsize {} take {} stop_loss {} take_profit {} top_size {}",
        tag_, barsize, param.take, param.stop_loss, param.take_profit, param.top_size);
}

void bartop_mode_t::init(const std::string& strategy_name)
{
    // 用 signal，无 bigsig / losswin；额外读 bar_size
    stat_.use_signal = true;
    strategy_parser_t::require_param(strategy_name, "bar_size");
    bar_size_ = strategy_parser_t::get_uint64_param(strategy_name, "bar_size");
    init_bartop_param(strategy_name, mode_param_);
}

void bartop_mode_t::show_param()
{
    print_param(mode_param_, bar_size_);
}
