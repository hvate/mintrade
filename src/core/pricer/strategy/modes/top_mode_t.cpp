/*
 * 2026 Hvate
 * All rights reserved.
 *
 * NEXT_TICK_TOP 模式（top_mode_t）— 采样窗口内累积信号，sample_etime 后一次性开仓。
 *
 * 在整条 Pricer 链路中的位置：
 *   PUB_MKT → top_md_logic → sample_stime~sample_etime 收集 sample_signals_
 *   → sample_etime 后 top_open_logic / top_std_logic / top_sum_logic
 *   → losswin_handler_t::place_adjust_orders（bracket 止盈止损）
 *   → check_points_flatten 成交量反转保护 → STOPPED。
 *
 * exec_mode=TOP：trade_logic 选 top/std/sum；flat_time 后强平并 STOPPED。
 * 配置见 init_top_param（本文件）。
 */

#include "../utils.h"
#include "pricer_modes.h"
#include "../signal_logic.h"
#include "../regression_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::nano_to_string;
using ploutus::utils::strategy_parser_t;

// 解析 TOP 策略 conf；trade_logic 缺省时 standardized=true→Std，否则 Top。
void top_mode_t::init_top_param(const std::string& strategy, top_param_t& param)
{
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "adjust");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "top_size");
    strategy_parser_t::require_param(strategy, "sample_stime");
    strategy_parser_t::require_param(strategy, "sample_etime");
    strategy_parser_t::require_param(strategy, "flat_time");

    param.take = strategy_parser_t::get_double_param(strategy, "take");

    // 交易逻辑由配置 trade_logic 指定，可为 "top"、"std" 或 "sum"；
    // 没指定时，standardized 为 true 用 "std"，否则用 "top"
    param.trade_logic = top_param_t::None;
    if (strategy_parser_t::has_param(strategy, "trade_logic"))
    {
        std::string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");
        if (trade_logic.find("top") != std::string::npos) param.trade_logic |= top_param_t::Top;

        if (trade_logic.find("std") != std::string::npos) param.trade_logic |= top_param_t::Std;

        if (trade_logic.find("sum") != std::string::npos) param.trade_logic |= top_param_t::StdSum;
    }
    else
    {
        if (strategy_parser_t::has_param(strategy, "standardized"))
        {
            if (strategy_parser_t::get_string_param(strategy, "standardized") == "true")
            {
                param.trade_logic |= top_param_t::Std;
            }
            else
            {
                param.trade_logic |= top_param_t::Top;
            }
        }
        else
        {
            param.trade_logic |= top_param_t::Top;
        }
    }

    std::vector<std::string> check_points_flatten;
    param.volume_reverse_ratio = NAN;
    if (strategy_parser_t::has_param(strategy, "check_points_flatten"))
    {
        check_points_flatten = strategy_parser_t::get_str_vec_param(strategy, "check_points_flatten");
        param.volume_reverse_ratio = strategy_parser_t::get_double_param(strategy, "volume_reverse_ratio");
    }

    init_checkpoints(param.check_points_flatten, check_points_flatten);
        
    param.px_move = false;
    if (strategy_parser_t::has_param(strategy, "px_move")) param.px_move = (strategy_parser_t::get_string_param(strategy, "px_move")=="true");

    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.top_size = strategy_parser_t::get_uint64_param(strategy, "top_size");
    param.sample_stime = str2nano(strategy_parser_t::get_string_param(strategy, "sample_stime"));
    param.sample_etime = str2nano(strategy_parser_t::get_string_param(strategy, "sample_etime"));
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    if (strategy_parser_t::has_param(strategy, "pos_thresh"))
    {
        param.pos_thresh = strategy_parser_t::get_double_param(strategy, "pos_thresh");
    }
    else
    {
        param.pos_thresh = 0.0001;
    }

    if (strategy_parser_t::has_param(strategy, "neg_thresh"))
    {
        param.neg_thresh = strategy_parser_t::get_double_param(strategy, "neg_thresh");
    }
    else
    {
        param.neg_thresh = -0.0001;
    }

    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);
    param.done = false;
    param.px_stime = NAN;

    param.start_volume = 0L;
    param.end_volume = 0L;
    param.base_volume = 0L;
    param.start_checkpoint = false;
}

// PUB_MKT 主入口：flat_time/CLOSE_TIME 强平 → 采样期累积 signal → sample_etime 开仓 → checkpoint 量反转检测。
void top_mode_t::top_md_logic()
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

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && param.start_volume == 0L)
    {
        param.start_volume = market_data_->volume;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize start_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.start_volume);
    }
    
    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} md_timestamp {} signal_timestamp {}", tag_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

    update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);
    if (stat_.time_status == regression_stat_t::TRADING_HOUR && nano_in_day(md_time) >= nano_in_day(param.sample_stime) && nano_in_day(md_time) <= nano_in_day(param.sample_etime))
    {
        if (std::isnan(param.px_stime))
        {
            param.px_stime = (market_data_->bid[0].price + market_data_->ask[0].price)/2;
            PLOUTUS_LOGD("{}[initialized_px_stime] md_time {} px {}", tag_, nano_to_string(md_time), param.px_stime);
        }

        if (!std::isnan(cmpl_signal.signal_value))
        {
            PLOUTUS_LOGD("{}[debug_signal] signal_time {} md_time {} signal_val {} raw_val {} mid_px {}", tag_, nano_to_string(cmpl_signal.lastupdate), nano_to_string(cmpl_signal.md_time), cmpl_signal.signal_value, cmpl_signal.raw_value, cmpl_signal.mid_px);
            sample_signals_.push_back(cmpl_signal.signal_value);
        }
    }

    // 采样结束后执行开仓逻辑
    if (stat_.time_status == regression_stat_t::TRADING_HOUR && nano_in_day(md_time) >= nano_in_day(param.sample_etime) && !param.done)
    {
        if ((param.trade_logic&top_param_t::Top) != 0)
        {
            top_open_logic();
        }
        else if ((param.trade_logic&top_param_t::Std) != 0)
        {
            top_std_logic();
        }
        else if ((param.trade_logic&top_param_t::StdSum) != 0)
        {
            top_sum_logic();
        }
        param.done = true;
        param.base_volume = market_data_->volume - param.start_volume;
        PLOUTUS_LOGW("{}[open_logic] timestamps {} start_volume {} current_volume {} base_volume {}", tag_, nano_to_string(md_time), param.start_volume, market_data_->volume, param.base_volume);
        unsubscribe_signal(feed_receptor());
    }

    // 到了检查点时刻：执行检查点逻辑
    if (stat_.time_status == regression_stat_t::TRADING_HOUR && stat_.trading_status != regression_stat_t::STOPPED && param.check_points_flatten[0] > 0L && nano_in_day(md_time) >= nano_in_day(param.check_points_flatten[0]))
    {
        param.end_volume = market_data_->volume;
        int64_t period_volume = param.start_checkpoint?param.end_volume-param.start_volume:0;
        PLOUTUS_LOGW("{}[check_points_flatten] timestamps {} start_volume {} end_volume {} period_volume {} base_volume {}", tag_, nano_to_string(md_time), param.start_volume, param.end_volume, period_volume, param.volume_reverse_ratio*param.base_volume);

        if (period_volume > param.volume_reverse_ratio*param.base_volume)
        {
            if (position.current_position != 0 || position.theo_position != 0)
            {
                for (auto id : losswin_order_id_)
                {
                    losswin_handler_->stop_order(id);
                }
            }
            
            PLOUTUS_LOGW("{} STOPPED due to volume_reverse", tag_);
            stat_.trading_status = regression_stat_t::STOPPED;
            return;
        }

        param.start_checkpoint = true;
        param.start_volume = market_data_->volume;
        for (uint64_t i = 0; i < 9; i++)
        {
            param.check_points_flatten[i] = param.check_points_flatten[i+1];
        }
        param.check_points_flatten[9] = 0L;
    }
}

// trade_logic=StdSum：样本求和后与 take 比较，决定 LONG/SHORT 目标仓。
void top_mode_t::top_sum_logic()
{
    auto& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    int64_t bid_qty = market_data_->bid[0].volume;
    int64_t ask_qty = market_data_->ask[0].volume;

    int64_t stdsum_signal = get_stdsum_signal(sample_signals_, param.take, param.pos_signal, param.neg_signal, tag_);
    int64_t target_qty = 0;
    if (stdsum_signal > 0)
    {
        target_qty = stat_.size;
    }
    else if (stdsum_signal < 0)
    {
        target_qty = -stat_.size;
    }

    PLOUTUS_LOGW("{}[top_sum_logic] {} exch_time {} bid {}@{} ask {}@{} {} SIGNAL", tag_, symbol_.contract, nano_to_string(exch_time_), bid_qty, bid, ask_qty, ask, (target_qty == 0 ? "NO" : (target_qty > 0) ? "LONG" : "SHORT"));

    if (target_qty != 0)
    {
        losswin_handler_->place_adjust_orders(exch_time_, target_qty, target_qty > 0 ? ask : bid, param.take_profit, param.stop_loss, symbol_.ticksize, param.adjust, losswin_order_id_, tag_);
    }
    else
    {
        stat_.trading_status = regression_stat_t::STOPPED;
    }
}

// trade_logic=Std：标准化 top 信号 + px_move 趋势过滤后开仓。
void top_mode_t::top_std_logic()
{
    auto& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    double px_etime = (bid + ask)/2;
    int64_t bid_qty = market_data_->bid[0].volume;
    int64_t ask_qty = market_data_->ask[0].volume;
    bool up_trend = (!param.px_move || px_etime > param.px_stime);
    bool down_trend = (!param.px_move || px_etime < param.px_stime);
    
    int64_t target_qty = 0;
    int64_t std_signal = get_std_signal(sample_signals_, param.take, param.pos_signal, param.neg_signal, param.pos_thresh, param.neg_thresh, up_trend, down_trend, tag_);
    if (std_signal > 0)
    {
        target_qty = stat_.size;
    }
    else if (std_signal < 0)
    {
        target_qty = -stat_.size;
    }
    PLOUTUS_LOGW("{}[top_std_logic] {} exch_time {} up_trend/down_trend {}/{} bid {}@{} ask {}@{} {} SIGNAL", tag_, symbol_.contract, 
        nano_to_string(exch_time_), up_trend, down_trend, bid_qty, bid, ask_qty, ask, (target_qty == 0 ? "NO" : (target_qty > 0) ? "LONG" : "SHORT"));

    if (target_qty != 0)
    {
        losswin_handler_->place_adjust_orders(exch_time_, target_qty, target_qty > 0 ? ask : bid, param.take_profit, param.stop_loss, symbol_.ticksize, param.adjust, losswin_order_id_, tag_);
    }
    else
    {
        stat_.trading_status = regression_stat_t::STOPPED;
    }
}

// trade_logic=Top：原始 top 分位信号 + 趋势过滤，place_adjust_orders 挂 bracket 单。
void top_mode_t::top_open_logic()
{
    auto& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    double px_etime = (bid + ask)/2;
    int64_t bid_qty = market_data_->bid[0].volume;
    int64_t ask_qty = market_data_->ask[0].volume;
    bool up_trend = (!param.px_move || px_etime > param.px_stime);
    bool down_trend = (!param.px_move || px_etime < param.px_stime);
        
    int64_t target_qty = 0;
    int64_t top_signal = get_top_signal(sample_signals_, param.take, param.pos_signal, param.neg_signal, param.pos_thresh, param.neg_thresh, up_trend, down_trend, tag_);
    if (top_signal > 0)
    {
        target_qty = stat_.size;
    }
    else if (top_signal < 0)
    {
        target_qty = -stat_.size;
    }

    PLOUTUS_LOGW("{}[top_open_logic] {} exch_time {} up_trend/down_trend {}/{} bid {}@{} ask {}@{} {} SIGNAL", tag_, 
        symbol_.contract, nano_to_string(exch_time_), up_trend, down_trend, bid_qty, bid, ask_qty, ask, (target_qty == 0 ? "NO" : (target_qty > 0) ? "LONG" : "SHORT"));

    if (target_qty != 0)
    {
        losswin_handler_->place_adjust_orders(exch_time_, target_qty, target_qty > 0 ? ask : bid, param.take_profit, param.stop_loss, symbol_.ticksize, param.adjust, losswin_order_id_, tag_);
    }
    else
    {
        stat_.trading_status = regression_stat_t::STOPPED;
    }
}

void top_mode_t::print_param(const top_param_t& param)
{
    PLOUTUS_LOGI("{}[top_param] take {} trade_logic {} px_move {} adjust {} {} {} {} "
        "{} stop_loss {} take_profit {} top_size {} sample_stime {} sample_etime {} flat_time {}"
        " pos_thresh {} neg_thresh {} volume_reverse_ratio {} check_points_flatten {} {} {} {} {}",
        tag_, param.take, param.trade_logic, param.px_move,
        param.adjust[0], param.adjust[1], param.adjust[2], param.adjust[3], 
        param.adjust[4], param.stop_loss, param.take_profit, param.top_size,
        nano_to_string(param.sample_stime), nano_to_string(param.sample_etime),
        nano_to_string(param.flat_time), param.pos_thresh, param.neg_thresh,
        param.volume_reverse_ratio, nano_to_string(param.check_points_flatten[0]),
        nano_to_string(param.check_points_flatten[1]), nano_to_string(param.check_points_flatten[2]),
        nano_to_string(param.check_points_flatten[3]), nano_to_string(param.check_points_flatten[4]));
}

void top_mode_t::init(const std::string& strategy_name)
{
    stat_.use_signal = true;
    stat_.use_losswin = true;
    init_top_param(strategy_name, mode_param_);
}

void top_mode_t::show_param()
{
    print_param(mode_param_);
    print_signal_param(param_.signal_param);
}
