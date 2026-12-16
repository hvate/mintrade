/*
 * 2026 Hvate
 * All rights reserved.
 *
 * VOLUME_BAR 模式（volume_bar_mode_t）— 成交量达 night_volume*volume_thresh 触发 checkpoint 交易。
 *
 * 链路：PUB_MKT → 累积 sample_signals_ → 量 bar 完成 → volume_bar_checkpoint_logic
 *   → mean/px/std 组合 signal → losswin place_adjust_orders。
 */

#include "pricer_modes.h"
#include "../utils.h"
#include "../regression_t.h"
#include "../signal_logic.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::nano_to_string;
using ploutus::utils::strategy_parser_t;

void volume_bar_mode_t::init_volume_bar_param(const std::string& strategy, volume_bar_param_t& param)
{
    strategy_parser_t::require_param(strategy, "mean_take");
    strategy_parser_t::require_param(strategy, "px_take");
    strategy_parser_t::require_param(strategy, "top_take");
    strategy_parser_t::require_param(strategy, "topstd_take");
    strategy_parser_t::require_param(strategy, "adjust");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "max_trades");
    strategy_parser_t::require_param(strategy, "flat_time");

    param.mean_take = strategy_parser_t::get_double_param(strategy, "mean_take");
    param.px_take = strategy_parser_t::get_double_param(strategy, "px_take");
    param.top_take = strategy_parser_t::get_double_param(strategy, "top_take");
    param.topstd_take = strategy_parser_t::get_double_param(strategy, "topstd_take");

    param.position = 0;
    param.night_volume = 0;
    param.current_volume = 0;

    if (strategy_parser_t::has_param(strategy, "night_volume")) param.night_volume = strategy_parser_t::get_uint64_param(strategy, "night_volume");

    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.max_trades = strategy_parser_t::get_uint64_param(strategy, "max_trades");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.volume_thresh = strategy_parser_t::get_double_param(strategy, "volume_thresh");
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.start_px = NAN;
    param.end_px = NAN;
    
    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    param.trade_logic = volume_bar_param_t::None;
    std::string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");
    if (trade_logic.find("mean") != std::string::npos) param.trade_logic |= volume_bar_param_t::Mean;

    if (trade_logic.find("px") != std::string::npos) param.trade_logic |= volume_bar_param_t::Px;

    if (trade_logic.find("std") != std::string::npos) param.trade_logic |= volume_bar_param_t::TopStd;

    if (trade_logic.find("top") != std::string::npos) param.trade_logic |= volume_bar_param_t::Top;
}

// PUB_MKT：量 bar 阈值检测 → checkpoint_logic；flat_time 强平。
void volume_bar_mode_t::volume_bar_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;
    auto& param = mode_param_;

    if (stat_.trading_status == regression_stat_t::STOPPED)
    {
        PLOUTUS_LOGI("{} md_timestamp {} STOPPED", tag_, nano_to_string(md_time));
        if (position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGI("{} md_timestamp {} unsubscribed", tag_, nano_to_string(md_time));
            unsubscribe_all(feed_receptor());
        }
        return;
    }

    // 停止条件：
    // 1. 已进入收盘前的 CLOSE_TIME 时段（如收盘前 10 秒）
    // 2. 在交易时段内且已过 param.flat_time（如 15:00）；限定交易时段是因为可能收到前一晚的夜盘行情
    if ((stat_.time_status == regression_stat_t::TRADING_HOUR  && nano_in_day(md_time) >= nano_in_day(param.flat_time)) || stat_.time_status == regression_stat_t::CLOSE_TIME)
    {
        if (position.current_position != 0 || position.theo_position != 0)
        {
            PLOUTUS_LOGW("{} timestamps {} force to close pos {} theo {}", tag_, nano_to_string(md_time), position.current_position, position.theo_position);
            for (auto id : losswin_order_id_)
            {
                losswin_handler_->stop_order(id);
            }
        }

        PLOUTUS_LOGW("{} STOPPED", tag_);
        stat_.trading_status = regression_stat_t::STOPPED;
        return;
    }
    
    // 不满足交易条件（交易状态、时段、行情状态）时不做交易
    if (stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}", tag_, market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));
        return;
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && param.current_volume == 0L)
    {
        param.current_volume = market_data_->volume;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize current_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.current_volume);
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && param.night_volume == 0L)
    {
        param.night_volume = market_data_->volume;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize night_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.night_volume);
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && std::isnan(param.start_px))
    {
        param.start_px = (market_data_->bid[0].price + market_data_->ask[0].price)/2;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize start_px {}", tag_, market_data_->contract, nano_to_string(md_time), param.start_px);
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && param.current_volume == 0L)
    {
        param.current_volume = market_data_->volume;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize current_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.current_volume);
    }
    
    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);

    if (stat_.time_status == regression_stat_t::TRADING_HOUR)
    {
        if (!std::isnan(cmpl_signal.signal_value))
        {
            PLOUTUS_LOGD("{}[debug_signal] signal_time {} md_time {} signal_val {} raw_val {} mid_px {}", tag_, nano_to_string(cmpl_signal.lastupdate), nano_to_string(cmpl_signal.md_time), cmpl_signal.signal_value, cmpl_signal.raw_value, cmpl_signal.mid_px);
            sample_signals_.push_back(cmpl_signal.signal_value);
        }
    }
    
    // 到了检查点时刻：执行检查点逻辑
    if (stat_.time_status == regression_stat_t::TRADING_HOUR && market_data_->volume > param.current_volume + param.night_volume*param.volume_thresh && param.max_trades > 0)
    {
        PLOUTUS_LOGW("{}[volume_bar_checkpoint] exch_time {} current_volume {} prev_volume {} "
            "night_volume {} volume_thresh {} remain_trades {}",
            tag_, nano_to_string(md_time),
            market_data_->volume, param.current_volume,
            param.night_volume, param.volume_thresh, param.max_trades);
        
        param.max_trades -= 1;
        param.end_px = (market_data_->bid[0].price + market_data_->ask[0].price)/2;
        volume_bar_checkpoint_logic();
        sample_signals_.clear();
        param.start_px = (market_data_->bid[0].price + market_data_->ask[0].price)/2;
        param.current_volume = market_data_->volume;
    }
}

// 量 bar 收盘：trade_logic 位掩码组合 mean/px/std 信号，开平并更新 param.position。
void volume_bar_mode_t::volume_bar_checkpoint_logic()
{
    auto& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    int64_t bid_qty = market_data_->bid[0].volume;
    int64_t ask_qty = market_data_->ask[0].volume;
   
    int64_t px_signal = 0;
    int64_t std_signal = 0;
    int64_t mean_signal = 0;
    if ((param.trade_logic&volume_bar_param_t::Mean) != 0)
    {
        mean_signal = get_mean_signal(sample_signals_, param.mean_take, param.pos_signal, param.neg_signal, tag_);
    }

    if ((param.trade_logic&volume_bar_param_t::Px) != 0) px_signal = get_px_signal(param.start_px, param.end_px, param.px_take, tag_);

    if ((param.trade_logic&volume_bar_param_t::TopStd) != 0)
    {
        std_signal = get_std_signal(sample_signals_, param.topstd_take, param.pos_signal, param.neg_signal, 0, 0, true, true, tag_);
    }
        
    int64_t open_qty = 0;
    int64_t close_qty = 0;
    std::string signal_type = "NO";
    std::string action_type = "NOTHING";
    int64_t signal = mean_signal + px_signal + std_signal;

    if (signal > 0)
    {
        open_qty = (param.position > 0 ? 0 : stat_.size);
        close_qty = (param.position < 0 ? -param.position : 0);
        signal_type = "LONG";
        if (open_qty != 0 && close_qty == 0)
        {
            action_type = "OPEN_LONG";
        }
        else if (open_qty != 0 && close_qty != 0)
        {
            action_type = "REVERSE_LONG";
        }
    }
    else if (signal < 0)
    {
        open_qty = (param.position < 0 ? 0 : -stat_.size);
        close_qty = (param.position > 0 ? -param.position : 0);
        signal_type = "SHORT";
        if (open_qty != 0 && close_qty == 0)
        {
            action_type = "OPEN_SHORT";
        }
        else if (open_qty != 0 && close_qty != 0)
        {
            action_type = "REVERSE_SHORT";
        }
    }
    PLOUTUS_LOGW("{}[volume_bar_logic] {} exch_time {} signal {} mean_signal {} px_signal {} std_signal {} bid {}@{} ask {}@{} {} SIGNAL do {} open_qty {} close_qty {} prev_pos {}", 
        tag_, symbol_.contract, nano_to_string(exch_time_), signal, mean_signal, px_signal, std_signal, bid_qty, bid, ask_qty, ask, signal_type, action_type, open_qty, close_qty, param.position);

    if (close_qty != 0)
    {
        PLOUTUS_LOGI("{}[volume_bar_logic] exch_time {} FLATTEN prev POSITION {}", tag_, nano_to_string(exch_time_), (param.position == 0 ? "NO" : (param.position > 0 ? "LONG" : "SHORT")));
        for (std::vector<uint64_t>::iterator it = losswin_order_id_.begin(); it != losswin_order_id_.end();)
        {
            losswin_handler_->stop_order(*it);
            it = losswin_order_id_.erase(it);
        }
    }

    if (open_qty != 0)
    {
        losswin_handler_->place_adjust_orders(exch_time_, open_qty, open_qty > 0 ? ask : bid, param.take_profit, param.stop_loss, symbol_.ticksize, param.adjust, losswin_order_id_, tag_);
    }

    param.position = param.position + close_qty + open_qty;
    if (param.position != 0) param.done = true;
}

void volume_bar_mode_t::volume_bar_log_pnl()
{
    losswin_handler_->log_summary(losswin_order_id_);
}

void volume_bar_mode_t::print_param(const volume_bar_param_t& param)
{
    PLOUTUS_LOGI("{}[volume_bar_param] mean_take {} px_take {} "
        "top_take {} topstd_take {} adjust {} {} {} {} {} stop_loss {} " 
        "take_profit {} max_trades {} night_volume {} volume_thresh {} trade_logic {}",
        tag_, param.mean_take, param.px_take, param.top_take, param.topstd_take,
        param.adjust[0], param.adjust[1], param.adjust[2], param.adjust[3], 
        param.adjust[4], param.stop_loss, param.take_profit, param.max_trades,
        param.night_volume, param.volume_thresh, param.trade_logic);
}

void volume_bar_mode_t::init(const std::string& strategy_name)
{
    stat_.use_signal = true;
    stat_.use_losswin = true;
    init_volume_bar_param(strategy_name, mode_param_);
}

void volume_bar_mode_t::show_param()
{
    print_param(mode_param_);
    print_signal_param(param_.signal_param);
}
