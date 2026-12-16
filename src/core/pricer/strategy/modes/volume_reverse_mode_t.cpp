/*
 * 2026 Hvate
 * All rights reserved.
 *
 * VOLUME_REVERSE 模式（volume_reverse_mode_t）— checkpoint 上量突变 + mean/px/std 信号开平。
 *
 * 链路：PUB_MKT → base_volume 校准 → checkpoints 到期 → volume_reverse_checkpoint_logic
 *   → period_volume > volume_thresh*base_volume 且 signal 方向一致时 bracket 开仓。
 */

#include "pricer_modes.h"
#include "../utils.h"
#include "../regression_t.h"
#include "../signal_logic.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using ploutus::time::str2nano;
using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;
using ploutus::time::nano_in_day;
using ploutus::time::nano_to_string;

void volume_reverse_mode_t::init_volume_reverse_param(const std::string& strategy, volume_reverse_param_t& param)
{
    strategy_parser_t::require_param(strategy, "mean_take");
    strategy_parser_t::require_param(strategy, "px_take");
    strategy_parser_t::require_param(strategy, "std_take");
    strategy_parser_t::require_param(strategy, "adjust");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "base_volume_time");
    strategy_parser_t::require_param(strategy, "volume_thresh");
    strategy_parser_t::require_param(strategy, "checkpoints");
    strategy_parser_t::require_param(strategy, "flat_time");
    strategy_parser_t::require_param(strategy, "trade_logic");
    strategy_parser_t::require_param(strategy, "one_reverse");

    param.base_volume = 0L;
    param.px_take = strategy_parser_t::get_double_param(strategy, "px_take");
    param.std_take = strategy_parser_t::get_double_param(strategy, "std_take");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.mean_take = strategy_parser_t::get_double_param(strategy, "mean_take");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.volume_thresh = strategy_parser_t::get_double_param(strategy, "volume_thresh");
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.one_reverse = (strategy_parser_t::get_string_param(strategy, "one_reverse") == "true");
    param.base_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "base_volume_time"));
    param.done = false;

    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    std::vector<std::string> checkpoint_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    init_checkpoints(param.checkpoints, checkpoint_inputs);

    param.trade_logic = volume_reverse_param_t::None;
    std::string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");

    if (trade_logic.find("mean") != std::string::npos) param.trade_logic |= volume_reverse_param_t::Mean;

    if (trade_logic.find("px") != std::string::npos) param.trade_logic |= volume_reverse_param_t::Px;

    if (trade_logic.find("std") != std::string::npos) param.trade_logic |= volume_reverse_param_t::Std;

    param.position = 0;
    param.end_px = NAN;
    param.start_px = NAN;
    param.end_volume = 0L;
    param.start_volume = 0L;
    param.start_checkpoint = false;
}

// PUB_MKT：base_volume 初始化 → checkpoint 采样/触发 reverse_checkpoint_logic。
void volume_reverse_mode_t::volume_reverse_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;
    auto& param = mode_param_;

    if (stat_.trading_status == regression_stat_t::STOPPED)
    {
        PLOUTUS_LOGI("{} md_timestamp {} STOPPED", tag_, nano_to_string(md_time));
        if ((position.current_position == 0) && (position.theo_position == 0))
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
        if ((position.current_position != 0) || (position.theo_position != 0))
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

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && nano_in_day(md_time) >= nano_in_day(param.base_volume_time) && param.end_volume == 0L)
    {
        param.end_volume = market_data_->volume;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize end_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.end_volume);
        param.base_volume = param.end_volume - param.start_volume;
    }

    if (param.start_checkpoint)
    {
        auto& last_signal = param_.signal_param.last_signal;
        auto& cmpl_signal = param_.signal_param.cmpl_signal;
        update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);
        
        if (stat_.time_status == regression_stat_t::TRADING_HOUR)
        {
            if (!std::isnan(cmpl_signal.signal_value))
            {
                PLOUTUS_LOGD("{}[debug_signal] signal_time {} md_time {} signal_val {} raw_val {} mid_px {}", 
                    tag_, nano_to_string(cmpl_signal.lastupdate), nano_to_string(cmpl_signal.md_time), cmpl_signal.signal_value, cmpl_signal.raw_value, cmpl_signal.mid_px);
                sample_signals_.push_back(cmpl_signal.signal_value);
            }
        }
    }
    
    if ((param.base_volume == 0L) || (param.one_reverse && param.done)) return;

    // 到了检查点时刻：执行检查点逻辑
    if (stat_.time_status == regression_stat_t::TRADING_HOUR && param.checkpoints[0] > 0L && nano_in_day(md_time) >= nano_in_day(param.checkpoints[0]))
    {
        param.end_volume = market_data_->volume;
        param.end_px = (market_data_->bid[0].price + market_data_->ask[0].price)/2;
        if (param.start_checkpoint)
        {
            volume_reverse_checkpoint_logic();
        }
        else
        {
            param.start_checkpoint = true;
        }

        sample_signals_.clear();
        param.start_volume = market_data_->volume;
        param.start_px = (market_data_->bid[0].price + market_data_->ask[0].price)/2;
        
        for (uint64_t i = 0; i < 9; i++)
        {
            param.checkpoints[i] = param.checkpoints[i+1];
        }
        param.checkpoints[9] = 0L;
    }
}

// checkpoint：period 成交量超阈值且 composite signal 同向时 OPEN/REVERSE，adjust[] 挂 bracket。
void volume_reverse_mode_t::volume_reverse_checkpoint_logic()
{
    auto& param = mode_param_;
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    int64_t bid_qty = market_data_->bid[0].volume;
    int64_t ask_qty = market_data_->ask[0].volume;

    int64_t px_signal = 0;
    int64_t std_signal = 0;
    int64_t mean_signal = 0;
    if ((param.trade_logic&volume_reverse_param_t::Mean) != 0)
    {
        mean_signal = get_mean_signal(sample_signals_, param.mean_take, param.pos_signal, param.neg_signal, tag_);
    }

    if ((param.trade_logic&volume_reverse_param_t::Px) != 0) px_signal = get_px_signal(param.start_px, param.end_px, param.px_take, tag_);

    if ((param.trade_logic&volume_reverse_param_t::Std) != 0)
    {
        std_signal = get_std_signal(sample_signals_, param.std_take, param.pos_signal, param.neg_signal, 0, 0, true, true, tag_);
    }
        
    int64_t open_qty = 0;
    int64_t close_qty = 0;
    std::string signal_type = "NO";
    std::string action_type = "NOTHING";
    int64_t signal = mean_signal + px_signal + std_signal;

    if ((param.end_volume - param.start_volume) > (param.volume_thresh*param.base_volume) && signal > 0)
    {
        signal_type = "LONG";
        open_qty = (param.position > 0 ? 0 : stat_.size);
        close_qty = (param.position < 0 ? - param.position : 0);

        if (open_qty != 0 && close_qty == 0)
        {
            action_type = "OPEN_LONG";
        }
        else if (open_qty != 0 && close_qty != 0)
        {
            action_type = "REVERSE_LONG";
        }
    }
    else if ((param.end_volume - param.start_volume) > (param.volume_thresh*param.base_volume) && signal < 0)
    {
        signal_type = "SHORT";
        open_qty = (param.position < 0 ? 0 : -stat_.size);
        close_qty = (param.position > 0 ? -param.position : 0);
        if (open_qty != 0 && close_qty == 0)
        {
            action_type = "OPEN_SHORT";
        }
        else if (open_qty != 0 && close_qty != 0)
        {
            action_type = "REVERSE_SHORT";
        }
    }

    PLOUTUS_LOGW("{}[reverse_volume_logic] {} exch_time {} start_v {} end_v {} "
        "base_v {} v_thres {} signal {} mean_signal {} px_signal {} std_signal {} "
        "bid {}@{} ask {}@{} {} SIGNAL do {} open_qty {} close_qty {} prev_pos {}",
        tag_, symbol_.contract, nano_to_string(exch_time_),
        param.start_volume, param.end_volume, param.base_volume, param.volume_thresh,
        signal, mean_signal, px_signal, std_signal, 
        bid_qty, bid, ask_qty, ask, signal_type, action_type,
        open_qty, close_qty, param.position);

    if (close_qty != 0)
    {
        PLOUTUS_LOGI("{}[reverse_volume_logic] exch_time {} FLATTEN prev POSITION {}", tag_, nano_to_string(exch_time_), (param.position == 0 ? "NO" : (param.position > 0 ? "LONG" : "SHORT")));
        for (auto it = losswin_order_id_.begin(); it != losswin_order_id_.end();)
        {
            losswin_handler_->stop_order(*it);
            it = losswin_order_id_.erase(it);
        }
    }

    if (open_qty != 0)
    {
        for (uint64_t i = 0; i < 5; i++)
        {
            double adjust = param.adjust[i];
            if (std::isnan(adjust)) continue;

            double target_px;
            if (adjust >= 0)
            {
                target_px = (open_qty > 0 ? ask - adjust*symbol_.ticksize : bid + adjust*symbol_.ticksize);
            }
            else
            {
                target_px = (open_qty > 0 ? ask : bid);
            }

            double profit_px = (open_qty > 0 ? target_px + symbol_.ticksize*param.take_profit : target_px - symbol_.ticksize*param.take_profit);
            double loss_px = (open_qty > 0 ? target_px - symbol_.ticksize*param.stop_loss : target_px + symbol_.ticksize*param.stop_loss);

            uint64_t id;
            if (adjust >= 0)
            {
                id = losswin_handler_->place_limit_order(exch_time_, open_qty, target_px, profit_px, loss_px);
            }
            else
            {
                id = losswin_handler_->place_market_order(exch_time_, open_qty, profit_px, loss_px);
            }

            losswin_order_id_.push_back(id);
            PLOUTUS_LOGW("{}[position_reverse_logic] exch_time {} adjust {} local_id {} {}@{} profit {} loss {}", tag_, nano_to_string(exch_time_), adjust, id, open_qty, target_px, profit_px, loss_px);
        }
    }
    param.position = param.position + close_qty + open_qty;
    if (param.position != 0) param.done = true;
}

void volume_reverse_mode_t::volume_reverse_log_pnl()
{
    losswin_handler_->log_summary(losswin_order_id_);
}

void volume_reverse_mode_t::print_param(const volume_reverse_param_t& param)
{
    PLOUTUS_LOGI("{}[volume_reverse_param] mean_take {} px_take {} std_take {} "
        "adjust {} {} {} {} {} stop_loss {} take_profit {} checkpoints {} " 
        "{} {} {} {} {} {} {} {} {} base_volume_time {} volume_thresh {} trade_logic {}",
        tag_, param.mean_take, param.px_take, param.std_take,
        param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4],
        param.stop_loss, param.take_profit,
        nano_to_string(param.checkpoints[0]),
        nano_to_string(param.checkpoints[1]),
        nano_to_string(param.checkpoints[2]),
        nano_to_string(param.checkpoints[3]),
        nano_to_string(param.checkpoints[4]),
        nano_to_string(param.checkpoints[5]),
        nano_to_string(param.checkpoints[6]),
        nano_to_string(param.checkpoints[7]),
        nano_to_string(param.checkpoints[8]),
        nano_to_string(param.checkpoints[9]),
        nano_to_string(param.base_volume_time),
        param.volume_thresh, param.trade_logic);
}

void volume_reverse_mode_t::init(const std::string& strategy_name)
{
    stat_.use_signal = true;
    stat_.use_losswin = true;
    init_volume_reverse_param(strategy_name, mode_param_);
}

void volume_reverse_mode_t::show_param()
{
    print_param(mode_param_);
    print_signal_param(param_.signal_param);
}
