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
using ploutus::pricer::strategy::get_stdsum_signal;
using ploutus::time::sec_to_nano;
using ploutus::time::nano_to_string;
using ploutus::time::nano_in_day;
using ploutus::time::nano_is_day;

void regression_t::top_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    auto & param = param_.data.top;

    if (stat_.trading_status==regression_stat_t::STOPPED)
    {
        logger_t::info("{} md_timestamp {} STOPPED",
                       LOG_, nano_to_string(md_time));
        if (position.current_position==0 &&
            position.theo_position == 0)
        {
            logger_t::info("{} md_timestamp {} unsubscribed",
                           LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }
        return;
    }

    // stop condition
    // 1. close_time, eg. 10 seconds before close time
    // 2. after param.flat_time (15:00) AND before night time since we may receive previous night data
    if ((stat_.time_status==regression_stat_t::TRADING_HOUR  && nano_in_day(md_time) >= nano_in_day(param.flat_time))
        || stat_.time_status==regression_stat_t::CLOSE_TIME)
    {
        if (position.current_position!=0 || position.theo_position!=0)
        {
            logger_t::warn("{} timestamps {} force to close pos {} theo {}",
                           LOG_, nano_to_string(md_time),
                           position.current_position,
                           position.theo_position);
            for (auto id : losswin_order_id_)
            {
                losswin_handler_->stop_order(id);
            }
        }
        logger_t::warn("{} STOPPED", LOG_);
        stat_.trading_status = regression_stat_t::STOPPED;
        return;
    }
    
    //conditions that we don't do any trades
    if (stat_.time_status!=regression_stat_t::TRADING_HOUR ||
        stat_.mkt_status!=regression_stat_t::NORMAL)
    {
        logger_t::verbose("{} contract {} timestamp {} "
                          "skip trade logic trade {} mkt {} time {}",
                          LOG_, md_->contract, nano_to_string(md_time),
                          int(stat_.trading_status),
                          int(stat_.mkt_status),
                          int(stat_.time_status));
        return;
    }

    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && param.start_volume==0L)
    {
        param.start_volume = md_->volume;
        logger_t::warn("{} contract {} timestmap {} initialize start_volume {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.start_volume);
    }
    
    auto & last_signal = param_.signal_param.last_signal;
    auto & cmpl_signal = param_.signal_param.cmpl_signal;
    logger_t::verbose("{} md_timestamp {} signal_timestamp {}",
                      LOG_, nano_to_string(md_time),
                      nano_to_string(last_signal.lastupdate));

    update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);
    
    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && nano_in_day(md_time) >= nano_in_day(param.sample_stime)
        && nano_in_day(md_time) <= nano_in_day(param.sample_etime))
    {
        if (std::isnan(param.px_stime))
        {
            param.px_stime = (md_->bid[0].price + md_->ask[0].price)/2;
            logger_t::verbose("{} [initialized_px_stime] md_time {} px {}",
                              LOG_, nano_to_string(md_time), param.px_stime);
        }
        if (!std::isnan(cmpl_signal.signal_value))
        {
            logger_t::verbose("{} [debug_signal] signal_time {} md_time {}"
                              "signal_val {} raw_val {} mid_px {} ",
                              LOG_, nano_to_string(cmpl_signal.lastupdate),
                              nano_to_string(cmpl_signal.md_time),
                              cmpl_signal.signal_value, cmpl_signal.raw_value, cmpl_signal.mid_px);
            sample_signals_.push_back(cmpl_signal.signal_value);
        }
    }

    //open logic
    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && nano_in_day(md_time) >= nano_in_day(param.sample_etime)
        && !param.done)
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
        param.base_volume = md_->volume - param.start_volume;
        logger_t::warn("{} [open_logic] timestamps {} "
                       "start_volume {} current_volume {} base_volume {}",
                       LOG_, nano_to_string(md_time),
                       param.start_volume, md_->volume, param.base_volume);
        unsubscribe_signal(shared_from_this());
    }

    //checkpoint logic
    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && stat_.trading_status != regression_stat_t::STOPPED
        && param.check_points_flatten[0] > 0L
        && nano_in_day(md_time) >= nano_in_day(param.check_points_flatten[0]))
    {
        param.end_volume = md_->volume;
        int64_t period_volume = param.start_checkpoint?param.end_volume-param.start_volume:0;
        logger_t::warn("{} [check_points_flatten] timestamps {} "
                       "start_volume {} end_volume {} period_volume {} base_volume {}",
                       LOG_, nano_to_string(md_time),
                       param.start_volume, param.end_volume,
                       period_volume, param.volume_reverse_ratio*param.base_volume);
        if (period_volume > param.volume_reverse_ratio*param.base_volume)
        {
            if (position.current_position!=0 || position.theo_position!=0)
            {
                for (auto id : losswin_order_id_)
                {
                    losswin_handler_->stop_order(id);
                }
            }
            
            logger_t::warn("{} STOPPED due to volume_reverse", LOG_);
            stat_.trading_status = regression_stat_t::STOPPED;
            return;
        }

        param.start_checkpoint = true;
        param.start_volume = md_->volume;
        for (uint64_t i=0; i<9; i++)
        {
            param.check_points_flatten[i] = param.check_points_flatten[i+1];
        }
        param.check_points_flatten[9] = 0L;
    }
    
}

void regression_t::top_sum_logic()
{
    auto & param = param_.data.top;
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    double px_etime = (bid+ask)/2;
    int64_t bid_qty = md_->bid[0].volume;
    int64_t ask_qty = md_->ask[0].volume;
    uint64_t md_time = md_->timestamps.exchange;

    int64_t stdsum_signal = get_stdsum_signal(sample_signals_, param.take, param.pos_signal, param.neg_signal, LOG_);
    int64_t target_qty = 0;
    if (stdsum_signal > 0)
    {
        target_qty = stat_.size;
    }
    else if (stdsum_signal < 0)
    {
        target_qty = -stat_.size;
    }

    logger_t::warn("{} [TOP_sum_logic] {} exch_time {} "
                   "bid {}@{} ask {}@{} {} SIGNAL",
                   LOG_, symbol_.contract, nano_to_string(exch_time_), 
                   bid_qty, bid, ask_qty, ask,
                   (target_qty==0? "NO" : (target_qty>0)?"LONG":"SHORT"));

    if (target_qty != 0)
    {
        losswin_handler_->place_adjust_orders(
            exch_time_,
            target_qty,
            target_qty>0? ask : bid,
            param.take_profit,
            param.stop_loss,
            symbol_.ticksize,
            param.adjust,
            losswin_order_id_,
            LOG_);
    }
    else
    {
        stat_.trading_status = regression_stat_t::STOPPED;
    }
}

void regression_t::top_std_logic()
{
    auto & param = param_.data.top;
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    double px_etime = (bid+ask)/2;
    int64_t bid_qty = md_->bid[0].volume;
    int64_t ask_qty = md_->ask[0].volume;
    uint64_t md_time = md_->timestamps.exchange;
    bool up_trend = (!param.px_move || px_etime>param.px_stime);
    bool down_trend = (!param.px_move || px_etime<param.px_stime);
    
    int64_t std_signal = get_std_signal(
        sample_signals_,
        param.take,
        param.pos_signal,
        param.neg_signal,
        param.pos_thresh,
        param.neg_thresh,
        up_trend,
        down_trend,
        LOG_);
    int64_t target_qty = 0;
    if (std_signal > 0)
    {
        target_qty = stat_.size;
    }
    else if (std_signal < 0)
    {
        target_qty = -stat_.size;
    }

    logger_t::warn("{} [TOP_std_logic] {} exch_time {} "
                   "up_trend/down_trend {}/{} "
                   "bid {}@{} ask {}@{} {} SIGNAL",
                   LOG_, symbol_.contract, nano_to_string(exch_time_),
                   up_trend, down_trend,
                   bid_qty, bid, ask_qty, ask,
                   (target_qty==0? "NO" : (target_qty>0)?"LONG":"SHORT"));

    if (target_qty != 0)
    {
        losswin_handler_->place_adjust_orders(
            exch_time_,
            target_qty,
            target_qty>0? ask : bid,
            param.take_profit,
            param.stop_loss,
            symbol_.ticksize,
            param.adjust,
            losswin_order_id_,
            LOG_);
    }
    else
    {
        stat_.trading_status = regression_stat_t::STOPPED;
    }
}

void regression_t::top_open_logic()
{
    auto & param = param_.data.top;
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    double px_etime = (bid+ask)/2;
    int64_t bid_qty = md_->bid[0].volume;
    int64_t ask_qty = md_->ask[0].volume;
    uint64_t md_time = md_->timestamps.exchange;
    bool up_trend = (!param.px_move || px_etime>param.px_stime);
    bool down_trend = (!param.px_move || px_etime<param.px_stime);
        
    int64_t top_signal = get_top_signal(
        sample_signals_,
        param.take,
        param.pos_signal,
        param.neg_signal,
        param.pos_thresh,
        param.neg_thresh,
        up_trend,
        down_trend,
        LOG_);
    int64_t target_qty = 0;
    if (top_signal > 0)
    {
        target_qty = stat_.size;
    }
    else if (top_signal < 0)
    {
        target_qty = -stat_.size;
    }

    logger_t::warn("{} [TOP_open_logic] {} exch_time {} "
                   " up_trend/down_trend {}/{} "
                   "bid {}@{} ask {}@{} {} SIGNAL",
                   LOG_, symbol_.contract, nano_to_string(exch_time_), 
                   up_trend, down_trend,
                   bid_qty, bid, ask_qty, ask,
                   (target_qty==0? "NO" : (target_qty>0)?"LONG":"SHORT"));

    if (target_qty != 0)
    {
        losswin_handler_->place_adjust_orders(
            exch_time_,
            target_qty,
            target_qty>0? ask : bid,
            param.take_profit,
            param.stop_loss,
            symbol_.ticksize,
            param.adjust,
            losswin_order_id_,
            LOG_);
    }
    else
    {
        stat_.trading_status = regression_stat_t::STOPPED;
    }
}

void regression_t::top_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}
