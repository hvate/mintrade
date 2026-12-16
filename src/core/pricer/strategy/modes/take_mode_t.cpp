/*
 * 2026 Hvate
 * All rights reserved.
 *
 * TAKE 模式（take_mode_t：NEXT_TICK_MR / NEXT_TICK_MR_BIG_SIG；same_tick_mode_t：SAME_TICK_TAKER）
 * — take_md_logic / prepare_take_order / take_trading_logic。
 *
 * 在整条 Pricer 链路中的位置：
 *   Ss PUB_MKT → regression_t::recv → mode_->on_market → take_md_logic
 *   → update_cmpl_signal（PUB_SIG 加权合成）→ update_bigsig → prepare_take_order
 *   → order_handler_t::smart_limit / smart_market / gfd_limit → Ts PLC_ORD
 *   → ORD_STS → on_result（默认：update_trading_status）。
 *
 * exec_mode / pricer_type（strategy_info.conf）：
 *   · NEXT_TICK_MR / SAME_TICK_TAKER / NEXT_TICK_MR_BIG_SIG：tgt_px 与 take/low_take 档位比较
 *   · LIMIT / AG_LIMIT / MARKET / GFD_LIMIT：take_trading_logic 内下单分支
 *   · same_tick_*：SAME_TICK_TAKER 时在 tick 内信号更新即触发
 *
 * 配置：take、low_take、late_exec → init_take_param（本文件；FAST / PATS 也用）。
 */

#include "pricer_modes.h"
#include "../signal_logic.h"
#include "../regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

#include <algorithm>

using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;
using ploutus::time::nano_to_string;

// 从 strategy 名读取 take/low_take；late_exec 缺省 450（供 fast_trading_logic 使用）。
void take_mode_t::init_take_param(const std::string& strategy, take_param_t& param)
{
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "low_take");
    param.take     = strategy_parser_t::get_double_param(strategy, "take");
    param.low_take = strategy_parser_t::get_double_param(strategy, "low_take");

    if (strategy_parser_t::has_param(strategy, "late_exec"))
    {
        param.late_exec = strategy_parser_t::get_uint64_param(strategy, "late_exec");
        if (param.late_exec >= 1000000000ULL)
        {
            // 单位是纳秒；>= 1 秒基本是填错了单位，但仍按原值 sleep（fast_trading_logic 会拆成秒 + 纳秒）
            PLOUTUS_LOGW("[regression] late_exec is in nanoseconds and looks too large strategy={} late_exec={}", strategy, param.late_exec);
        }
    }
    else
    {
        param.late_exec = 450;
    }
}

// PUB_MKT 主入口（NEXT_TICK_MR）：校验 trading/time/mkt 状态 → 更新 cmpl_signal → take_trading_logic。
// 非交易时段：STOPPED+空仓 unsubscribe；actual≠theo 强平；theo≠0 撤全部挂单。
void take_mode_t::take_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;

    // 非 TRADING / TRADING_HOUR / NORMAL：不进入 take 逻辑
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}", tag_, 
            market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", tag_, nano_to_string(md_time));
            unsubscribe_all(feed_receptor());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}", tag_, 
                market_data_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }

        if (position.theo_position != 0) order_handler_->cancel_all_orders();
        return;
    }

    if (position.theo_position != 0 && stat_.exec_mode != regression_stat_t::GFD_LIMIT)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to theo pos {} last_order_time {}", tag_, market_data_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to last_order_time {}", tag_, market_data_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} md_timestamp {} signal_timestamp {}", tag_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

    bool updated = update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);
    if (updated) update_bigsig(param_.bigsig_param, cmpl_signal);

    take_trading_logic();
    return;
}

// SAME_TICK_TAKER：同一 PUB_MKT tick 内若信号更新则立即 take_trading_logic。
void same_tick_mode_t::same_tick_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip same_tick trade logic trade {} mkt {} time {}", tag_, market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", tag_, nano_to_string(md_time));
            unsubscribe_all(feed_receptor());
        }

        if (position.current_position != 0 && position.theo_position == 0) close_all_position();

        if (position.theo_position != 0) order_handler_->cancel_all_orders();
        return;
    }

    if (position.theo_position != 0 && stat_.exec_mode != regression_stat_t::GFD_LIMIT)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip same_tick trade logic due to theo pos {} last_order_time {}", tag_, market_data_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip same_tick trade logic due to last_order_time {}", tag_, market_data_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{}[same_tick] md_timestamp {} signal_timestamp {}", tag_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

    bool updated = update_cmpl_signal_same_tick(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);
    if (updated)
    {
        update_bigsig(param_.bigsig_param, cmpl_signal);
        take_trading_logic();
    }
}

// PUB_SIG 先于 PUB_MKT 到达时：same_tick 路径下仅信号更新触发交易。
void same_tick_mode_t::same_tick_signal_logic()
{
    if (!market_data_) return;

    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        return;
    }

    if (position.theo_position != 0 && stat_.exec_mode != regression_stat_t::GFD_LIMIT) return;

    if (exch_time_ <= order_handler_->get_last_order_time()) return;

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    bool updated = update_cmpl_signal_same_tick(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);
    if (!updated) return;

    update_bigsig(param_.bigsig_param, cmpl_signal);
    take_trading_logic();
}

// 根据 prepare_take_order 输出的 volume/cancel 执行撤单与下单。
// cancel≠0 时先 cancel_all（GFD_LIMIT 换向）；volume 经 cap_by_open_orders 收紧后按 exec_mode 选 smart/aggressive/market/gfd。
void take_mode_t::take_trading_logic()
{
    std::unique_lock<std::recursive_mutex> lock(strategy_mutex_);
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    uint64_t md_time = market_data_->timestamps.exchange;

    int64_t volume;
    int64_t cancel;
    prepare_take_order(volume, cancel);

    // prepare_take_order 判断要不要撤掉挂着的 GFD 限价单（只有 exec_mode 为 GFD_LIMIT 时才会要求撤）
    if (cancel != 0) order_handler_->cancel_all_orders();

    if (volume != 0) volume = cap_by_open_orders(volume);
    
    if (volume != 0)
    {
        switch (stat_.exec_mode)
        {
            case regression_stat_t::LIMIT:
                order_handler_->smart_limit_order(md_time, volume);
                break;

            case regression_stat_t::AG_LIMIT:
                order_handler_->aggressive_limit_order(md_time, volume);
                break;

            case regression_stat_t::MARKET:
                order_handler_->smart_market_order(md_time, volume);
                break;

            case regression_stat_t::GFD_LIMIT:
                order_handler_->gfd_limit_order(md_time, volume, volume > 0 ? bid : ask);
                break;

            default:
                PLOUTUS_LOGE("{} unknown exec mode {}", tag_, int(stat_.exec_mode));
                break;
        }
    }
}


// theo_position 是买卖在途量的代数和：反向单还没撤掉、或者刚发出还没收到回报（挂单表里没有，撤不到）时，
// 买卖相抵会把总挂单量藏起来，按它算出的量再下单，实际挂单会超过 size。
// 这里按最坏情况再收一次：已有的同向在途单全部成交、这笔也成交后，持仓不超过 size；超出的部分本 tick 不下。
int64_t take_mode_t::cap_by_open_orders(int64_t volume)
{
    const int64_t size = stat_.size;
    const int64_t curr_pos = order_handler_->get_position().current_position;
    int64_t capped = volume;
    int64_t open = 0;
    if (volume > 0)
    {
        open = order_handler_->open_buy_volume();
        capped = std::min<int64_t>(volume, std::max<int64_t>(size - curr_pos - open, 0));
    }
    else if (volume < 0)
    {
        open = order_handler_->open_sell_volume();
        capped = std::max<int64_t>(volume, std::min<int64_t>(-size - curr_pos + open, 0));
    }
    
    if (capped != volume)
    {
        PLOUTUS_LOGI("{}[take] volume {} capped to {}: position {} open_{} {} size {}", 
            tag_, volume, capped, curr_pos, volume > 0 ? "buy" : "sell", open, size);
    }
    return capped;
}


// 核心定价：tgt_px = signal_value*ticksize + mid_px，与 buy/sell take/low_take 档位比较。
// 输出 volume（目标手数）与 cancel（需撤销的 theo 挂单量）；受 max_size 与 curr/theo 约束。
void take_mode_t::prepare_take_order(int64_t& volume, int64_t& cancel)
{
    volume = 0;
    cancel = 0;

    auto& param  = mode_param_;
    auto& bigsig = param_.bigsig_param.bigsig;
    auto& signal = param_.signal_param.cmpl_signal;

    if (signal.lastupdate == 0)
    {
        PLOUTUS_LOGW("{}[take] cmpl_signal not ready, skip", tag_);
        return;
    }

    if (!std::isfinite(signal.mid_px) || signal.mid_px <= 0 || !std::isfinite(signal.signal_value))
    {
        PLOUTUS_LOGE("{}[take] invalid cmpl_signal mid_px {} value {}, skip", tag_, signal.mid_px, signal.signal_value);
        return;
    }

    // ---- ticksize / 盘口有效性 ----
    if (symbol_.ticksize <= 0)
    {
        PLOUTUS_LOGE("{}[take] invalid ticksize {}, skip", tag_, symbol_.ticksize);
        return;
    }
    
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    if (!std::isfinite(bid) || !std::isfinite(ask) || bid <= 0 || ask <= 0 || ask < bid)
    {
        PLOUTUS_LOGW("{}[take] invalid bid/ask {}/{}, skip", tag_, bid, ask);
        return;
    }

    double base_px = get_mid_px(market_data_);
    if (!std::isfinite(base_px) || base_px <= 0)
    {
        PLOUTUS_LOGW("{}[take] invalid mid_px from md {}, skip", tag_, base_px);
        return;
    }

    uint64_t md_time = market_data_->timestamps.exchange;
    double spread    = (market_data_->ask[0].price - market_data_->bid[0].price) / symbol_.ticksize;
    
    // ---- 合并 NEXT_TICK_MR / SAME_TICK_TAKER，仅参考 mid 不同 ----
    double tgt_px  = signal.signal_value * symbol_.ticksize + signal.mid_px;

    double buy_take_px      = base_px + (spread-1 + param.take) * symbol_.ticksize;
    double sell_take_px     = base_px - (spread-1 + param.take) * symbol_.ticksize;
    double sell_low_take_px = base_px - (spread-1 + param.low_take) * symbol_.ticksize;
    double buy_low_take_px  = base_px + (spread-1 + param.low_take) * symbol_.ticksize;
    
    PLOUTUS_LOGD("{}[trading_logic] signal_value {} signal_lastupdate {} signal_md_time {} " 
        "signal_mid_px {} bigsig_value {} bigsig_time {} md_time {} base_px {} spread {} tgt_px {} take {} low take {}" ,
        tag_, signal.signal_value, nano_to_string(signal.lastupdate), nano_to_string(signal.md_time), signal.mid_px,
        bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), nano_to_string(md_time), base_px, spread, tgt_px, param.take, param.low_take);

    bool buy_signal   = false;
    bool sell_signal  = false;
    bool short_signal = false;
    bool cover_signal = false;

    switch (stat_.pricer_type)
    {
        case regression_stat_t::NEXT_TICK_MR:
        case regression_stat_t::SAME_TICK_TAKER:
            buy_signal   = (tgt_px > buy_take_px);
            short_signal = (tgt_px < sell_take_px);
            cover_signal = (tgt_px > buy_low_take_px);
            sell_signal  = (tgt_px < sell_low_take_px);
            break;

        case regression_stat_t::NEXT_TICK_MR_BIG_SIG:
        {
            bool bigsig_ready = param_.bigsig_param.is_ready;
            buy_signal   = bigsig_ready && (tgt_px > buy_take_px  && bigsig.bigsig_value >= 0);
            short_signal = bigsig_ready && (tgt_px < sell_take_px && bigsig.bigsig_value <= 0);
            cover_signal = (tgt_px > buy_low_take_px)  || (bigsig_ready && bigsig.bigsig_value > 0);
            sell_signal  = (tgt_px < sell_low_take_px) || (bigsig_ready && bigsig.bigsig_value < 0);
            break;
        }

        default:
            PLOUTUS_LOGE("{}[take_logic] wrong pricer_type {}", tag_, int(stat_.pricer_type));
            return;
    }

    int64_t max_size = stat_.size;
    auto position = order_handler_->get_position();
    const int64_t theo_pos = position.theo_position;         // IOC 下单时应为 0
    const int64_t curr_pos = position.current_position;
    const bool allow_buy   = (curr_pos + theo_pos < max_size);
    const bool allow_sell  = (curr_pos + theo_pos > -max_size);

    const int buy_limit  = ( max_size - curr_pos);
    const int sell_limit = (-max_size - curr_pos);

    // ---- 同向挂单扣减额度，反向挂单先撤 ----
    if (buy_signal && allow_buy)
    {
        if (theo_pos < 0) cancel = theo_pos;                 // 反向（卖）挂单撤销
        volume = buy_limit - std::max<int64_t>(theo_pos, 0); // 同向（买）挂单扣减
    }
    else if (short_signal && allow_sell)
    {
        if (theo_pos > 0) cancel = theo_pos;                  // 反向（买）挂单撤销
        volume = sell_limit - std::min<int64_t>(theo_pos, 0); // 同向（卖）挂单扣减，注意符号
    }
    // ---- 弱信号：只往平仓方向走。实际持仓与信号同向才平；反向在途单撤掉；不能因为 theo 里有反向单就再加单 ----
    else if (sell_signal && (curr_pos + theo_pos > 0))
    {
        if (theo_pos > 0) cancel = theo_pos;                                      // 在途买单撤销

        if (curr_pos > 0) volume = -curr_pos - std::min<int64_t>(theo_pos, 0);    // 平多，已在途的卖单扣减
    }
    else if (cover_signal && (curr_pos + theo_pos) < 0)
    {
        if (theo_pos < 0) cancel = theo_pos;                                     // 在途卖单撤销

        if (curr_pos < 0) volume = -curr_pos - std::max<int64_t>(theo_pos, 0);   // 平空，已在途的买单扣减
    }
    
    if (volume != 0 || cancel != 0)
    {
        PLOUTUS_LOGI("{}[calc_order] signal_val {} bigsig_value {} bigsig_time {} "
            "orderNum {} md_timestamp {} tgt_px {} base_px {} take {} low_take {} volume {} cancel {}",
            tag_, signal.signal_value, bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), 
            order_handler_->get_order_number(), nano_to_string(md_time), tgt_px, base_px, param.take, param.low_take, volume, cancel);
    }
}

void take_mode_t::print_param(const take_param_t& param)
{
    PLOUTUS_LOGI("{}[take_param] take {} low_take {}", tag_, param.take, param.low_take);
}

void take_mode_t::init(const std::string& strategy_name)
{
    stat_.use_signal = true;
    stat_.use_bigsig = true;
    init_take_param(strategy_name, mode_param_);
}

void take_mode_t::show_param()
{
    print_param(mode_param_);
    print_signal_param(param_.signal_param);
    print_bigsig_param(param_.bigsig_param);
}
