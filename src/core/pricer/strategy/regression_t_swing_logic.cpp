/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t SWING 模式实现 — 波段持仓 + trailing 止损 + bigsig 入场。
 *
 * 链路：PUB_MKT → swing_md_logic → update_cmpl_signal/bigsig → swing_trading_logic
 *   → smart_market_order 开平；trailing_px 随 mid 更新，回撤 stop_loss tick 或 take_profit 平仓。
 * exec_mode=SWING，复用 take_param（take 作为 bigsig 入场偏移）。
 */

#include "regression_t.h"
#include "signal_logic.h"

using ploutus::time::nano_to_string;
using namespace ploutus::pricer::strategy;

/** PUB_MKT：状态校验 → 信号/bigsig 更新 → swing_trading_logic。 */
void regression_t::swing_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    //conditions that we don't do any trades
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}", LOG_, md_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));
        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}", LOG_, md_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }

    if (position.theo_position != 0)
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
    swing_trading_logic();
    return;
}

/**
 * 持仓管理：bigsig 方向+价格满足 take 偏移时开仓；持仓中 trailing_stop 或 theo_u_pnl 达 take_profit 平仓。
 * 同一 bigsig 不重复下单（last_order_time < bigsig_time）。
 */
void regression_t::swing_trading_logic()
{
    auto& signal = param_.signal_param.cmpl_signal;
    auto& bigsig = param_.bigsig_param.bigsig;
    auto& param = param_.data.swing;
    
    std::unique_lock<std::recursive_mutex> lock(m_);
    uint64_t md_time = md_->timestamps.exchange;

    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    
    // we don't place multiple orders on same big sig
    int max_size = stat_.size;
    auto position = order_handler_->get_position();
    auto curr_pos = position.current_position;

    bool trailing_stop = false;
    if (curr_pos > 0)
    {
        param.trailing_px = std::max(param.trailing_px, (bid+ask)/2);
        trailing_stop = ((bid+ask)/2 <= param.trailing_px - param.stop_loss*symbol_.ticksize);
    }
    else if (curr_pos < 0)
    {
        param.trailing_px = std::min(param.trailing_px, (bid+ask)/2);
        trailing_stop = ((bid+ask)/2 >= param.trailing_px + param.stop_loss*symbol_.ticksize);
    }

    //double stop_loss   =-abs(curr_pos) * symbol_.ticksize * symbol_.multiplier * param.stop_loss;
    double take_profit = abs(curr_pos) * symbol_.ticksize * symbol_.multiplier * param.take_profit;
    int buy_limit  = max_size - curr_pos;
    int sell_limit =-max_size - curr_pos;
    double theo_u_pnl = position.theo_u_pnl;

    bool allow_buy   = (buy_limit > 0 && bigsig.bigsig_value>0 && bigsig.valid && ask <= bigsig.bigsig_px - param.take*symbol_.ticksize && order_handler_->get_last_order_time() < bigsig.bigsig_time);
    bool allow_short = (sell_limit < 0 && bigsig.bigsig_value<0 && bigsig.valid && bid >= bigsig.bigsig_px + param.take*symbol_.ticksize && order_handler_->get_last_order_time() < bigsig.bigsig_time);
    bool allow_cover = (curr_pos < 0 && (trailing_stop || theo_u_pnl >= take_profit));
    bool allow_sell  = (curr_pos > 0 && (trailing_stop || theo_u_pnl >= take_profit));

    if (allow_buy || allow_sell)
    {
        if (trailing_stop)
        {
            PLOUTUS_LOGD("{} trailing_stop trailing_px {} current_px {}", LOG_, param.trailing_px, (bid+ask)/2);
        }
        else
        {
            PLOUTUS_LOGD("{} take_profit current_px {} filled_px {}", LOG_, (bid+ask)/2, order_handler_->get_position().avg_target_price);
        }
    }
    
    if (allow_buy)
    {
        order_handler_->smart_market_order(md_time, buy_limit);
        param.trailing_px = (bid+ask)/2;
    }
    else if (allow_short)
    {
        order_handler_->smart_market_order(md_time, sell_limit);
        param.trailing_px = (bid+ask)/2;
    }
    else if (allow_cover || allow_sell)
    {
        order_handler_->smart_market_order(md_time, -curr_pos);
        param.trailing_px = NAN;
    }
    PLOUTUS_LOGD("{} [trading_logic] md_time {} "
                      "bigsig_value {} bigsig_time {} bigsig_px {} bid {} ask {} "
                      "max_size {} curr_pos {} theo_u {} "
                      "trailing_px {} stop_loss {}  take_profit {} "
                      "buy_limit {} sell_limit {} "
                      "allow_buy {} allow_short {} allow_cover {} allow_sell {}",
                      LOG_, nano_to_string(md_time),
                      bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time),
                      bigsig.bigsig_px, bid, ask,
                      max_size, curr_pos, theo_u_pnl,
                      param.trailing_px, param.stop_loss, take_profit,
                      buy_limit, sell_limit,
                      allow_buy, allow_short, allow_cover, allow_sell);
}

void regression_t::swing_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}
