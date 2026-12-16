/*
 * 2026 Hvate
 * All rights reserved.
 *
 * BAR_INTERVAL 模式（bar_interval_mode_t）— 定时 checkpoint 上 top 信号 + 价格相对 market_px 决策。
 *
 * 链路：PUB_MKT → 累积 sample_signals_ → checkpoints[i] 触发 bar_interval_checkpoint_logic
 *   → losswin bracket 开平；flat_time 后 STOPPED。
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

void bar_interval_mode_t::init_bar_interval_param(const std::string& strategy, bar_interval_param_t& param)
{
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "adjust");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "top_size");
    strategy_parser_t::require_param(strategy, "checkpoints");
    strategy_parser_t::require_param(strategy, "flat_time");

    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.standardized = false;
    if (strategy_parser_t::has_param(strategy, "standardized")) param.standardized = (strategy_parser_t::get_string_param(strategy, "standardized")=="true");

    param.top_size = strategy_parser_t::get_uint64_param(strategy, "top_size");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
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

    std::vector<std::string> checkpoint_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    init_checkpoints(param.checkpoints, checkpoint_inputs);

    param.position = 0;
    param.market_px = NAN;
}

// PUB_MKT：flat_time/STOPPED 处理 → 采样 → checkpoint 到期调用 checkpoint_logic。
void bar_interval_mode_t::bar_interval_md_logic()
{
    auto& param = mode_param_;
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;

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

    if (stat_.time_status == regression_stat_t::TRADING_HOUR && std::isnan(param.market_px))
    {
        param.market_px = (market_data_->bid[0].price + market_data_->ask[0].price) / 2;
        PLOUTUS_LOGW("{} contract {} timestmap {} initialize market_px {}", tag_, market_data_->contract, nano_to_string(md_time), param.market_px);
    }
    
    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} md_timestamp {} signal_timestamp {}", tag_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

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
    if (stat_.time_status == regression_stat_t::TRADING_HOUR && param.checkpoints[0] > 0L && nano_in_day(md_time) >= nano_in_day(param.checkpoints[0]))
    {
        bar_interval_checkpoint_logic();
        for (uint64_t i = 0; i < 9; i++)
        {
            param.checkpoints[i] = param.checkpoints[i+1];
        }
        param.checkpoints[9] = 0L;
    }
}

// checkpoint 交易：top 样本算 signal_value，结合 current_px vs market_px 决定 OPEN/REVERSE/FLAT；
// 平仓 stop_order；开仓按 adjust[] 挂 limit/market bracket。
void bar_interval_mode_t::bar_interval_checkpoint_logic()
{
    auto& param = mode_param_;
    param.pos_signal = NAN;
    param.neg_signal = NAN;

    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    int64_t bid_qty = market_data_->bid[0].volume;
    int64_t ask_qty = market_data_->ask[0].volume;

    double top_pos = NAN;
    double top_neg = NAN;
    double signal_value = 0.0;
    double current_px = (market_data_->bid[0].price + market_data_->ask[0].price) / 2;

    if (param.standardized)
    {
        get_top_sample_std(sample_signals_, param.top_size, top_pos, top_neg, tag_);
        if (top_pos == 0 || top_neg == 0)
        {
            PLOUTUS_LOGE("{}[bar_interval_checkpoint] ERROR: top_pos {} top_neg {}", tag_, top_pos, top_neg);
            return;
        }

        if (std::abs(top_pos) > std::abs(top_neg) && std::abs(top_pos) > 2) signal_value = std::abs(top_pos) / std::abs(top_neg) - 1;

        if (std::abs(top_neg) > std::abs(top_pos) && std::abs(top_neg) > 2) signal_value = -std::abs(top_neg) / std::abs(top_pos) + 1;
    }
    else
    {
        get_top_sample(sample_signals_, param.top_size, top_pos, top_neg, tag_);
        if (top_pos == 0 || top_neg == 0)
        {
            PLOUTUS_LOGE("{}[bar_interval_checkpoint] ERROR: top_pos {} top_neg {}", tag_, top_pos, top_neg);
            return;
        }
        
        if (std::abs(top_pos) > std::abs(top_neg)) signal_value = std::abs(top_pos) / std::abs(top_neg) - 1;

        if (std::abs(top_neg) > std::abs(top_pos)) signal_value = -std::abs(top_neg) / std::abs(top_pos) + 1;
    }

    int64_t open_qty = 0;
    int64_t close_qty = 0;
    std::string signal_type = "NO";
    std::string action_type = "NOTHING";
    if (current_px > (param.market_px + symbol_.ticksize) && signal_value > -param.take)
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
    else if (current_px > param.market_px + symbol_.ticksize && signal_value <= -param.take && param.position > 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_LONG";
    }
    else if (current_px < (param.market_px - symbol_.ticksize) && signal_value >= param.take && param.position > 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_LONG";
    }
    else if (current_px < (param.market_px - symbol_.ticksize) && signal_value < param.take)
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
    else if (current_px < (param.market_px - symbol_.ticksize) && signal_value > param.take && param.position < 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_SHORT";
    }
    else if (current_px > (param.market_px + symbol_.ticksize) && signal_value <= -param.take && param.position < 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_SHORT";
    }

    PLOUTUS_LOGW("{}[bar_interval_logic] {} exch_time {} pos/neg {}/{} signal_val {} take {} "
        "prev_x {} current_px {} bid {}@{} ask {}@{} {} SIGNAL do {} open_qty {} close_qty {} prev_pos {}",
        tag_, symbol_.contract, nano_to_string(exch_time_), top_pos, top_neg, signal_value, param.take, 
        param.market_px, current_px, bid_qty, bid, ask_qty, ask, signal_type, action_type, open_qty, close_qty, param.position);

    if (close_qty != 0)
    {
        PLOUTUS_LOGI("{}[bar_interval_logic] exch_time {} FLATTEN prev POSITION {}", 
            tag_, nano_to_string(exch_time_), (param.position == 0 ? "NO" : (param.position > 0 ? "LONG" : "SHORT")));

        for (std::vector<uint64_t>::iterator it = losswin_order_id_.begin(); it != losswin_order_id_.end(); )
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

            PLOUTUS_LOGW("{}[bar_interval_logic] exch_time {} adjust {} local_id {} {}@{} profit {} loss {}",
                tag_, nano_to_string(exch_time_), adjust, id, open_qty, target_px, profit_px, loss_px);
        }
    }
    param.position = param.position + close_qty + open_qty;
    param.market_px = current_px;
    sample_signals_.clear();
}

void bar_interval_mode_t::bar_interval_log_pnl()
{
    losswin_handler_->log_summary(losswin_order_id_);
}

void bar_interval_mode_t::print_param(const bar_interval_param_t& param)
{
    PLOUTUS_LOGI("{}[bar_interval_param] take {} standardized {} adjust {} {} {} {} {} "
        "stop_loss {} take_profit {} top_size {} checkpoints {} {} {} {} {} {} {} {} {} {} pos_thresh {} neg_thresh {}",
        tag_, param.take, param.standardized, param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4], param.stop_loss, param.take_profit,
        param.top_size, nano_to_string(param.checkpoints[0]), nano_to_string(param.checkpoints[1]),
        nano_to_string(param.checkpoints[2]), nano_to_string(param.checkpoints[3]), nano_to_string(param.checkpoints[4]),
        nano_to_string(param.checkpoints[5]), nano_to_string(param.checkpoints[6]), nano_to_string(param.checkpoints[7]),
        nano_to_string(param.checkpoints[8]), nano_to_string(param.checkpoints[9]), param.pos_thresh, param.neg_thresh);
}

void bar_interval_mode_t::init(const std::string& strategy_name)
{
    stat_.use_signal = true;
    stat_.use_losswin = true;
    init_bar_interval_param(strategy_name, mode_param_);
}

void bar_interval_mode_t::show_param()
{
    print_param(mode_param_);
    print_signal_param(param_.signal_param);
}
