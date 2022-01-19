/*
 * Copyrights (c) 2017 Ping Xu
 */

#include "regression_t.h"
#include "utils.h"
#include "signal_logic.h"
#include "../../time/utils.h"
#include "../../log/logger_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::log::logger_t;
using ploutus::pricer::strategy::is_valid;
using ploutus::pricer::strategy::get_mid_px;
using ploutus::pricer::strategy::get_weighted_px;
using ploutus::pricer::strategy::update_cmpl_signal;
using ploutus::time::nano_to_string;

void regression_t::pats_md_logic()
{
    //conditions that we don't do any trades
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    if (stat_.trading_status!=regression_stat_t::TRADING ||
        stat_.time_status!=regression_stat_t::TRADING_HOUR ||
        stat_.mkt_status!=regression_stat_t::NORMAL)
    {
        logger_t::verbose("{} contract {} timestamp {} "
                          "skip trade logic trade {} mkt {} time {}",
                          LOG_, md_->contract, nano_to_string(md_time),
                          int(stat_.trading_status),
                          int(stat_.mkt_status),
                          int(stat_.time_status));

        if (stat_.trading_status==regression_stat_t::STOPPED &&
            position.current_position == 0 &&
            !order_handler_->has_order())
        {
            logger_t::warn("{} unsubscribe all timestamp {}",
                           LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (order_handler_->has_order())
        {
            order_handler_->cancel_all_orders();
        }

        if (position.current_position != 0)
        {
            logger_t::verbose("{} contract {} timestamp {} "
                              "close all position curr {} theo {}",
                              LOG_, md_->contract, nano_to_string(md_time),
                              position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }
    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        logger_t::erro("{} contract {} timestamp {} "
                       "skip trade logic due to last_order_time {} ",
                       LOG_, md_->contract, nano_to_string(md_time),
                       nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    auto & last_signal = param_.signal_param.last_signal;
    auto & cmpl_signal = param_.signal_param.cmpl_signal;
    
    logger_t::verbose("{} md_timestamp {} signal_timestamp {}",
                      LOG_, nano_to_string(md_time), nano_to_string(last_signal.lastupdate));

    bool updated = update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);
    
    if (updated)
    {
        update_bigsig(param_.bigsig_param, cmpl_signal);
    }
    pats_trading_logic();
}

void regression_t::pats_trading_logic()
{
    auto cmpl_signal = param_.signal_param.cmpl_signal;
    auto param = param_.data.take;
    
    int wide = 5;

    double mid_px = (md_->bid[0].price + md_->ask[0].price)/2;
    double tgt_px = cmpl_signal.mid_px + cmpl_signal.signal_value * symbol_.ticksize;
    double curr_bid = md_->bid[0].price;
    double curr_ask = md_->ask[0].price;
    double low_take = param.low_take * symbol_.ticksize;
    double take = param.take * symbol_.ticksize;
    bool ask_signal = false;
    bool bid_signal = false;

    auto position = order_handler_->get_position();
    auto pos = position.current_position;
    bool is_long = (pos > 0);
    bool is_short = (pos < 0);
    int allow_bid = stat_.size - (pos>0 ? pos : 0);
    int allow_ask = stat_.size - (pos<0 ? -pos: 0);

    // buy at bid if bid_signal
    // sell at ask if ask_signal
    if (curr_ask-take>tgt_px && allow_ask>0)
    {
        ask_signal = true;
    }
    if (curr_bid+take<tgt_px && allow_bid>0)
    {
        bid_signal = true;
    }
    double best_bid = tgt_px + low_take;
    double best_ask = tgt_px - low_take;
    logger_t::info("{} pats_trading_logic curr_bid {} curr_ask {} tgt_px {} "
                                      "best_bid {} best_ask {} pos {} allow_bid {} allow_ask {} "
                   "bid_signal {} ask_signal {} total_cancel {}",
                   LOG_, curr_bid, curr_ask, tgt_px,
                   best_bid, best_ask, pos, allow_bid, allow_ask,
                   bid_signal, ask_signal, order_handler_->get_cancel_count());
    if (allow_bid <= 0)
    {
        logger_t::info("{} reach max long pos. cancel all bids");
        order_handler_->cancel_all_bids();
    }
    else
    {
        //cancel bids greater than best bid
        order_handler_->cancel_orders(true,  true,  best_bid);
        //cancel bids less than best_bid-wide*ticksize
        order_handler_->cancel_orders(true,  false, best_bid-wide*symbol_.ticksize);
    }
    
    if (allow_ask <= 0)
    {
        logger_t::info("{} reach max short pos. cancel all asks");
        order_handler_->cancel_all_asks();
    }
    else
    {
        //cancel asks less than best bid
        order_handler_->cancel_orders(false, false, best_ask);
        //cancel asks greater than best_ask+wide*ticksize
        order_handler_->cancel_orders(false, true,  best_ask+wide*symbol_.ticksize);
    }

    if (!order_handler_->has_bid(curr_bid) &&
        (bid_signal || is_short))
    {
        order_handler_->gfd_limit_order(exch_time_, 1, curr_bid);
    }
    if (!order_handler_->has_ask(curr_ask) &&
        (ask_signal || is_long))
    {
        order_handler_->gfd_limit_order(exch_time_, -1, curr_ask);
    }
    order_handler_->log();
}

void regression_t::pats_result_logic(int64_t filled_volume, double filled_price)
{
    order_handler_->log();
    update_trading_status();
}
