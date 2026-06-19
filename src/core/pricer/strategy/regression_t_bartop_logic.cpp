/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t BARTOP 模式实现 — 时间 bar 收束后 top 信号 + hl_ratio 开仓。
 *
 * 链路：PUB_MKT → update_bar_data → 新 bar 时 bartop_trading_logic（top 分位+前 bar HL 位置）
 *   → bar 内 bartop_check_limit（take_profit/stop_loss）；tick 间累积 sample_signals_。
 * exec_mode=BARTOP，bar_size 来自 regression_t 全局配置。
 */

#include "signal_logic.h"
#include "regression_t.h"

using ploutus::time::nano_to_string;
using namespace ploutus::pricer::strategy;

/** PUB_MKT：聚合 bar；新 bar → trading_logic，bar 内 → 采样 + check_limit。 */
void regression_t::bartop_md_logic()
{
    uint64_t stime = trading_hours_.get_stime();
    bool has_new_bar = update_bar_data(bar_data_, stime, param_.bar_size, md_);
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    //conditions that we don't do any trades
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} "
                          "skip trade logic trade {} mkt {} time {}",
                          LOG_, md_->contract, nano_to_string(md_time),
                          int(stat_.trading_status),
                          int(stat_.mkt_status),
                          int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} "
                              "close all position curr {} theo {}",
                              LOG_, md_->contract, nano_to_string(md_time),
                              position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }

    if (position.theo_position != 0)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} "
                       "skip trade logic due to theo pos {} last_order_time {}",
                       LOG_, md_->contract, nano_to_string(md_time),
                       position.theo_position,
                       nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} "
                       "skip trade logic due to last_order_time {} ",
                       LOG_, md_->contract, nano_to_string(md_time),
                       nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} md_timestamp {} signal_timestamp {}",
                      LOG_, nano_to_string(md_time),
                      nano_to_string(last_signal.lastupdate));
    update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);

    auto& param = param_.data.bartop;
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

/** bar 收盘：top_pos/top_neg 比值与 take、hl_ratio 联合决定 target_qty，smart_market 调仓。 */
void regression_t::bartop_trading_logic()
{
    auto position = order_handler_->get_position();
    auto& param = param_.data.bartop;
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    uint64_t md_time = md_->timestamps.exchange;

    param.prev_pos = 0.0;
    param.prev_neg = 0.0;
    std::sort(sample_signals_.begin(), sample_signals_.end());
    int64_t size = sample_signals_.size();
    if (size <= 50*int64_t(param.top_size))
    {
        PLOUTUS_LOGE("{} [BARTOP_TRADING_LOGIC] not enough sample signal "
                       "size {} top_size {}",
                       LOG_, size, param.top_size);
        return;
    }
    PLOUTUS_LOGW("{} [BARTOP_TRADING_LOGIC] md_time {} "
                   "sample_size {} top_size {} max {} min {}",
                   LOG_, nano_to_string(md_time),
                   size, param.top_size,
                   sample_signals_.at(size-1), sample_signals_.at(0));
    
    for (uint64_t i = 0; i < param.top_size;i++)
    {
        param.prev_pos += sample_signals_.at(size-1-i);
        param.prev_neg += sample_signals_.at(i);
        PLOUTUS_LOGD("{} [BARTOP_open_logic] top {} pos {} neg {}",
                          LOG_, i+1, sample_signals_.at(size-1-i), sample_signals_.at(i)); 
    }
    param.prev_pos = param.prev_pos / double(param.top_size);
    param.prev_neg = param.prev_neg / double(param.top_size);

    int64_t current_qty = position.current_position;
    int64_t target_qty = 0;

    bool reverse_take = (param.take < 0);
    if (bar_data_.size() < 2)
    {
        return;
    }

    double prev_high = bar_data_.at(bar_data_.size()-2).high_px;
    double prev_low  = bar_data_.at(bar_data_.size()-2).low_px;
    double mid_px = (bid+ask)/2;
    double hl_ratio = NAN;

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
        hl_ratio = (mid_px - prev_low)/(prev_high - prev_low);
    }
            
    //long
    if(std::abs(param.prev_pos/param.prev_neg)-1 > std::abs(param.take))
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
        PLOUTUS_LOGW("{} [BARTOP_open_logic] exch_time {} "
                       "mid_px {} high_px {} low_px {} hl_ratio {} "
                       "top_pos {} top_neg {} pos {}->{} px {}",
                       LOG_, nano_to_string(exch_time_),
                       (bid+ask)/2, prev_high, prev_low, param.hl_ratio,
                       param.prev_pos, param.prev_neg,
                       current_qty, target_qty, trade_px);
        order_handler_->smart_market_order(exch_time_, trade_qty);
    }
    else
    {
        PLOUTUS_LOGW("{} [BARTOP_open_logic] exch_time {} "
                       "mid_px {} high_px {} low_px {} hl_ratio {} "
                       "top_pos {} top_neg {} pos {}->{} px {}",
                       LOG_, nano_to_string(exch_time_),
                       (bid+ask)/2, prev_high, prev_low, param.hl_ratio,
                       param.prev_pos, param.prev_neg,
                       current_qty, current_qty, (bid+ask)/2);
    }
}

/** bar 内持仓：theo_u_pnl 触 take_profit 或 stop_loss 时市价平仓。 */
void regression_t::bartop_check_limit()
{
    auto& param = param_.data.bartop;
    auto position = order_handler_->get_position();
    int64_t curr_pos = position.current_position;
    if (curr_pos == 0)
    {
        return;
    }
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    double theo_u_pnl = position.theo_u_pnl;
    double take_profit = abs(curr_pos) * symbol_.ticksize * symbol_.multiplier * param.take_profit;
    double stop_loss   =-abs(curr_pos) * symbol_.ticksize * symbol_.multiplier * param.stop_loss;
        
    if (theo_u_pnl >= take_profit || theo_u_pnl <= stop_loss)
    {
        PLOUTUS_LOGW("{} [BARTOP_check_limit] exch_time {} "
                       "theo_u_pnl {} take_profit {} stop_loss {} pos {}->{} px {}",
                       LOG_, nano_to_string(exch_time_),
                       theo_u_pnl, take_profit, stop_loss,
                       curr_pos, 0, curr_pos<0 ? ask:bid);
        order_handler_->smart_market_order(exch_time_, -curr_pos);
    }
}

void regression_t::bartop_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}
