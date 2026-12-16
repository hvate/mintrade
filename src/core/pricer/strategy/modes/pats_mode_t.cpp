/*
 * 2026 Hvate
 * All rights reserved.
 *
 * SAME_TICK_PATS 模式（pats_mode_t）— GFD 双边挂单 + 动态撤单维护报价带。
 *
 * 链路：PUB_MKT → pats_md_logic → pats_trading_logic
 *   → cancel_orders 清理偏离 best_bid/best_ask 的挂单 → gfd_limit_order 在 bid/ask 补单。
 * tgt_px = mid_px + signal_value*ticksize；take/low_take 控制建仓与报价带宽度。
 * 复用 take_param（init 继承 take_mode_t）。
 */

#include "pricer_modes.h"
#include "../regression_t.h"
#include "../signal_logic.h"

using ploutus::time::nano_to_string;
using namespace ploutus::pricer::strategy;

// PUB_MKT：非交易时段 cancel+强平；信号更新后 pats_trading_logic。
void pats_mode_t::pats_md_logic()
{
    // 不满足交易条件（交易状态、时段、行情状态）时不做交易
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;
    uint64_t local_time = market_data_->timestamps.dataserver;

    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}", tag_, market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && !order_handler_->has_order())
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", tag_, nano_to_string(md_time));
            unsubscribe_all(feed_receptor());
        }

        if (order_handler_->has_order()) order_handler_->cancel_all_orders();

        if (position.current_position != 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}",
                tag_, market_data_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }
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

    bool updated = update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, tag_);
    if (updated) update_bigsig(param_.bigsig_param, cmpl_signal);

    pats_trading_logic();
}

// PATS 报价逻辑：tgt_px 与盘口比较产生 bid/ask_signal；维护 best_bid±wide 报价带；
// 缺单时在 curr_bid/curr_ask 补 GFD 1 手（含持仓方向平仓单）。
void pats_mode_t::pats_trading_logic()
{
    int wide = 5;
    auto param = mode_param_;
    auto cmpl_signal = param_.signal_param.cmpl_signal;
    
    double tgt_px = cmpl_signal.mid_px + cmpl_signal.signal_value * symbol_.ticksize;
    double curr_bid = market_data_->bid[0].price;
    double curr_ask = market_data_->ask[0].price;
    double low_take = param.low_take * symbol_.ticksize;
    double take = param.take * symbol_.ticksize;
    bool ask_signal = false;
    bool bid_signal = false;

    auto position = order_handler_->get_position();
    auto pos = position.current_position;
    bool is_long = (pos > 0);
    bool is_short = (pos < 0);
    int allow_bid = stat_.size - (pos > 0 ? pos : 0);
    int allow_ask = stat_.size - (pos < 0 ? -pos: 0);

    // 卖一比目标价高出 take 以上且还能开空时挂卖（ask_signal）；买一比目标价低 take 以上且还能开多时挂买（bid_signal）
    if (curr_ask-take > tgt_px && allow_ask > 0) ask_signal = true;

    if (curr_bid+take < tgt_px && allow_bid > 0) bid_signal = true;

    double best_bid = tgt_px + low_take;
    double best_ask = tgt_px - low_take;
    PLOUTUS_LOGI("{} pats_trading_logic curr_bid {} curr_ask {} tgt_px {} best_bid {} best_ask {} pos {} allow_bid {} allow_ask {} "
        "bid_signal {} ask_signal {} total_cancel {}",
        tag_, curr_bid, curr_ask, tgt_px, best_bid, best_ask, pos, allow_bid, allow_ask,
        bid_signal, ask_signal, order_handler_->get_cancel_count());

    if (allow_bid <= 0)
    {
        PLOUTUS_LOGI("{} reach max long pos. cancel all bids", tag_);
        order_handler_->cancel_all_bids();
    }
    else
    {
        // 撤掉价格高于 best_bid 的买单
        order_handler_->cancel_orders(true,  true,  best_bid);
        // 撤掉价格低于 best_bid − wide 个 tick 的买单
        order_handler_->cancel_orders(true,  false, best_bid-wide*symbol_.ticksize);
    }
    
    if (allow_ask <= 0)
    {
        PLOUTUS_LOGI("{} reach max short pos. cancel all asks", tag_);
        order_handler_->cancel_all_asks();
    }
    else
    {
        // 撤掉价格低于 best_ask 的卖单
        order_handler_->cancel_orders(false, false, best_ask);
        // 撤掉价格高于 best_ask + wide 个 tick 的卖单
        order_handler_->cancel_orders(false, true,  best_ask+wide*symbol_.ticksize);
    }

    if (!order_handler_->has_bid(curr_bid) && (bid_signal || is_short)) order_handler_->gfd_limit_order(exch_time_, 1, curr_bid);

    if (!order_handler_->has_ask(curr_ask) && (ask_signal || is_long)) order_handler_->gfd_limit_order(exch_time_, -1, curr_ask);

    order_handler_->log();
}

void pats_mode_t::on_result(int64_t filled_volume, double filled_price)
{
    order_handler_->log();
    update_trading_status();
}

