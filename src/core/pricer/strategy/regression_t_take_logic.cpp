/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t TAKE 模式实现 — take_md_logic / prepare_take_order / take_trading_logic。
 *
 * 在整条 Pricer 链路中的位置：
 *   Ss PUB_MKT → regression_t::recv → take_md_logic
 *   → update_cmpl_signal（PUB_SIG 加权合成）→ update_bigsig → prepare_take_order
 *   → order_handler_t::smart_limit / smart_market / gfd_limit → Ts PLC_ORD
 *   → ORD_STS → take_result_logic → update_trading_status。
 *
 * exec_mode / pricer_type（strategy_info.conf）：
 *   · NEXT_TICK_MR / SAME_TICK_TAKER / NEXT_TICK_MR_BIG_SIG：tgt_px 与 take/low_take 档位比较
 *   · LIMIT / AG_LIMIT / MARKET / GFD_LIMIT：take_trading_logic 内下单分支
 *   · same_tick_*：SAME_TICK_TAKER 时在 tick 内信号更新即触发
 *
 * 配置：take、low_take → init_take_param（regression_t_take_init.cpp）。
 */

#include "regression_t.h"
#include "signal_logic.h"

using ploutus::time::nano_to_string;
using namespace ploutus::pricer::strategy;

/**
 * PUB_MKT 主入口（NEXT_TICK_MR）：校验 trading/time/mkt 状态 → 更新 cmpl_signal → take_trading_logic。
 * 非交易时段：STOPPED+空仓 unsubscribe；actual≠theo 强平；theo≠0 撤全部挂单。
 */
void regression_t::take_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;

    // 非 TRADING / TRADING_HOUR / NORMAL：不进入 take 逻辑
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}", LOG_, 
            md_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}", LOG_, 
                md_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }

        if (position.theo_position != 0)
        {
            order_handler_->cancel_all_orders();
        }
        return;
    }

    if (position.theo_position != 0 && stat_.exec_mode != regression_stat_t::GFD_LIMIT)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to theo pos {} last_order_time {}", LOG_, md_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to last_order_time {} ", LOG_, md_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} md_timestamp {} signal_timestamp {}", LOG_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

    bool updated = update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);
    if (updated)
    {
        update_bigsig(param_.bigsig_param, cmpl_signal);
    }

    take_trading_logic();
    return;
}

/** SAME_TICK_TAKER：同一 PUB_MKT tick 内若信号更新则立即 take_trading_logic。 */
void regression_t::same_tick_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip same_tick trade logic trade {} mkt {} time {}", LOG_, md_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            close_all_position();
        }

        if (position.theo_position != 0)
        {
            order_handler_->cancel_all_orders();
        }
        return;
    }

    if (position.theo_position != 0 && stat_.exec_mode != regression_stat_t::GFD_LIMIT)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip same_tick trade logic due to theo pos {} last_order_time {}", LOG_, md_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip same_tick trade logic due to last_order_time {} ", LOG_, md_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    PLOUTUS_LOGD("{} [same_tick] md_timestamp {} signal_timestamp {}", LOG_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

    bool updated = update_cmpl_signal_same_tick(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);
    if (updated)
    {
        update_bigsig(param_.bigsig_param, cmpl_signal);
        take_trading_logic();
    }
}

/** PUB_SIG 先于 PUB_MKT 到达时：same_tick 路径下仅信号更新触发交易。 */
void regression_t::same_tick_signal_logic()
{
    if (!md_)
    {
        return;
    }

    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        return;
    }

    if (position.theo_position != 0 && stat_.exec_mode != regression_stat_t::GFD_LIMIT)
    {
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        return;
    }

    auto& last_signal = param_.signal_param.last_signal;
    auto& cmpl_signal = param_.signal_param.cmpl_signal;
    bool updated = update_cmpl_signal_same_tick(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);
    if (!updated)
    {
        return;
    }

    update_bigsig(param_.bigsig_param, cmpl_signal);
    take_trading_logic();
}

/**
 * 根据 prepare_take_order 输出的 volume/cancel 执行撤单与下单。
 * cancel≠0 时先 cancel_all（GFD_LIMIT 换向）；volume 按 exec_mode 选 smart/aggressive/market/gfd。
 */
void regression_t::take_trading_logic()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    uint64_t md_time = md_->timestamps.exchange;

    int64_t volume;
    int64_t cancel;
    prepare_take_order(volume, cancel);

    //check if we need to cancel gfd limit order
    //only valid when exec_mode is GFD_LIMIT
    if (cancel != 0)
    {
        order_handler_->cancel_all_orders();
    }
    
    if (volume != 0)
    {
        if (stat_.exec_mode == regression_stat_t::LIMIT)
        {
            order_handler_->smart_limit_order(md_time, volume);
        }
        else if (stat_.exec_mode == regression_stat_t::AG_LIMIT)
        {
            order_handler_->aggressive_limit_order(md_time, volume);
        }
        else if (stat_.exec_mode == regression_stat_t::MARKET)
        {
            order_handler_->smart_market_order(md_time, volume);
        }
        else if (stat_.exec_mode == regression_stat_t::GFD_LIMIT)
        {
            order_handler_->gfd_limit_order(md_time, volume, volume > 0 ? bid : ask);
        }
        else
        {
            PLOUTUS_LOGE("{} unknown exec mode {}", LOG_, int(stat_.exec_mode));
        }
    }
}

/**
 * 核心定价：tgt_px = signal_value*ticksize + mid_px，与 buy/sell take/low_take 档位比较。
 * 输出 volume（目标手数）与 cancel（需撤销的 theo 挂单量）；受 max_size 与 curr/theo 约束。
 */
void regression_t::prepare_take_order(int64_t& volume, int64_t& cancel)
{
    volume = 0;
    cancel = 0;

    auto& param  = param_.data.take;
    auto& bigsig = param_.bigsig_param.bigsig;
    auto& signal = param_.signal_param.cmpl_signal;

    if (signal.lastupdate == 0)
    {
        PLOUTUS_LOGW("{} [take] cmpl_signal not ready, skip", LOG_);
        return;
    }

    if (!std::isfinite(signal.mid_px) || signal.mid_px <= 0 || !std::isfinite(signal.signal_value))
    {
        PLOUTUS_LOGE("{} [take] invalid cmpl_signal mid_px {} value {}, skip", LOG_, signal.mid_px, signal.signal_value);
        return;
    }

    // ---- ticksize / 盘口有效性 ----
    if (symbol_.ticksize <= 0)
    {
        PLOUTUS_LOGE("{} [take] invalid ticksize {}, skip", LOG_, symbol_.ticksize);
        return;
    }
    
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    if (!std::isfinite(bid) || !std::isfinite(ask) || bid <= 0 || ask <= 0 || ask < bid)
    {
        PLOUTUS_LOGW("{} [take] invalid bid/ask {}/{}, skip", LOG_, bid, ask);
        return;
    }

    double base_px = get_mid_px(md_);
    if (!std::isfinite(base_px) || base_px <= 0)
    {
        PLOUTUS_LOGW("{} [take] invalid mid_px from md {}, skip", LOG_, base_px);
        return;
    }

    uint64_t md_time = md_->timestamps.exchange;
    double spread    = (md_->ask[0].price - md_->bid[0].price) / symbol_.ticksize;
    
    // ---- 合并 NEXT_TICK_MR / SAME_TICK_TAKER，仅参考 mid 不同 ----
    double ref_mid = (stat_.pricer_type == regression_stat_t::SAME_TICK_TAKER) ? base_px : signal.mid_px;
    double tgt_px  = signal.signal_value * symbol_.ticksize + signal.mid_px;

    double buy_take_px      = base_px + (spread-1 + param.take) * symbol_.ticksize;
    double sell_take_px     = base_px - (spread-1 + param.take) * symbol_.ticksize;
    double sell_low_take_px = base_px - (spread-1 + param.low_take) * symbol_.ticksize;
    double buy_low_take_px  = base_px + (spread-1 + param.low_take) * symbol_.ticksize;
    
    PLOUTUS_LOGD("{} [trading_logic] signal_value {} signal_lastupdate {} signal_md_time {} " 
        "signal_mid_px {} bigsig_value {} bigsig_time {} md_time {} base_px {} spread {} tgt_px {} take {} low take {}" ,
        LOG_, signal.signal_value, nano_to_string(signal.lastupdate), nano_to_string(signal.md_time), signal.mid_px,
        bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), nano_to_string(md_time), base_px, spread, tgt_px, param.take, param.low_take);

    bool buy_signal   = false;
    bool sell_signal  = false;
    bool short_signal = false;
    bool cover_signal = false;

    if (stat_.pricer_type == regression_stat_t::NEXT_TICK_MR || stat_.pricer_type == regression_stat_t::SAME_TICK_TAKER)
    {
        buy_signal   = (tgt_px > buy_take_px);
        short_signal = (tgt_px < sell_take_px);
        cover_signal = (tgt_px > buy_low_take_px);
        sell_signal  = (tgt_px < sell_low_take_px);
    }
    else if (stat_.pricer_type == regression_stat_t::NEXT_TICK_MR_BIG_SIG)
    {
        bool bigsig_ready = param_.bigsig_param.is_ready;
        buy_signal   = bigsig_ready && (tgt_px > buy_take_px  && bigsig.bigsig_value >= 0);
        short_signal = bigsig_ready && (tgt_px < sell_take_px && bigsig.bigsig_value <= 0);
        cover_signal = (tgt_px > buy_low_take_px)  || (bigsig_ready && bigsig.bigsig_value > 0);
        sell_signal  = (tgt_px < sell_low_take_px) || (bigsig_ready && bigsig.bigsig_value < 0);
    }
    else
    {
        PLOUTUS_LOGE("{} [take_logic] wrong pricer_type {}", LOG_, int(stat_.pricer_type));
        return;
    }

    int64_t max_size = stat_.size;
    auto position = order_handler_->get_position();
    const int64_t theo_pos = position.theo_position;         //should be 0 when exec is IOC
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
    else if ((sell_signal && curr_pos + theo_pos > 0) || (cover_signal && curr_pos + theo_pos < 0))
    {
        volume = -curr_pos;
        cancel = theo_pos;
    }
    
    if (volume != 0 || cancel != 0)
    {
        PLOUTUS_LOGI("{} [calc_order] signal_val {} bigsig_value {} bigsig_time {} "
            "orderNum {} md_timestamp {} tgt_px {} base_px {} take {} low_take {} volume {} cancel {}",
            LOG_, signal.signal_value, bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), 
            order_handler_->get_order_number(), nano_to_string(md_time), tgt_px, base_px, param.take, param.low_take, volume, cancel);
    }
}

/** ORD_STS 终态回报：刷新 trading_status（如 PSEUDO_TRADING 冷却）。 */
void regression_t::take_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}
