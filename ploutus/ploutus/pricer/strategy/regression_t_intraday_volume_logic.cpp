/*
 * Copyrights (c) 2017 Ping Xu
 */

#include "regression_t.h"
#include "../../time/utils.h"
#include "../../log/logger_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::log::logger_t;
using ploutus::time::nano_to_string;
using ploutus::time::nano_in_day;
using ploutus::time::nano_is_day;

void regression_t::intraday_volume_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    auto & param = param_.data.intraday_volume;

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
    if ((stat_.time_status==regression_stat_t::TRADING_HOUR
         && nano_in_day(md_time) >= nano_in_day(param.flat_time))
        || stat_.time_status==regression_stat_t::CLOSE_TIME)
    {
        losswin_handler_->terminate(param.terminate);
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

    if (nano_in_day(md_time) >= nano_in_day(param.open_volume_time)
        && param.open_volume==0)
    {
        param.open_volume = md_->volume;
        logger_t::warn("{} contract {} timestamp {} initialize open_volume {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.open_volume);
        return;
    }

    if (nano_in_day(md_time) <= nano_in_day(param.base_volume_time))
    {
        param.base_volume = md_->volume - param.open_volume;
        return;
    }
    else if (!param.base_volume_done)
    {
        logger_t::warn("{} contract {} timestmap {} base_volume {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.base_volume);
        param.base_volume_done = true;
        return;
    }

    if (param.stage>=5)
    {
        return;
    }
    
    // finish initializing base_volume
    bool checkpoint = false;
    if (nano_in_day(md_time) >= nano_in_day(param.check_points[param.stage])
        && !param.done)
    {
        param.stage += 1;
        checkpoint = true;
    }

    if (param.stage==0 || param.stage>5 || param.done)
    {
        return;
    }

    if (!checkpoint)
    {
        param.px_close = md_->lastprice;
        param.oi_close = md_->openinterest;
        param.end_volume = md_->volume;
        return;
    }

    //checkpoint logic
    if (nano_in_day(md_time) == nano_in_day(param.check_points[param.stage-1]))
    {
        param.px_close = md_->lastprice;
        param.oi_close = md_->openinterest;
        param.end_volume = md_->volume;
    }

    logger_t::warn("{} contract {} timestamp {} "
                   "pxoi {}/{} {}/{} "
                   "current_volume {} base_volume {} thresh {}",
                   LOG_, md_->contract, nano_to_string(md_time), 
                   param.px_open, param.px_close, param.oi_open, param.oi_close,
                   param.end_volume-param.start_volume,
                   param.base_volume,
                   param.volume_thresh[param.stage-1]);

    if (param.stage > 1
        && param.end_volume-param.start_volume > param.volume_thresh[param.stage-1]*param.base_volume
        && param.oi_close > param.oi_open
        && param.px_close != param.px_open)
    {
        double bid = md_->bid[0].price;
        double ask = md_->ask[0].price;
        int64_t bid_qty = md_->bid[0].volume;
        int64_t ask_qty = md_->ask[0].volume;
        logger_t::warn("{} [INTRADAY_VOLUME] {} exch_time {} "
                       "current_volume {} start_volume {} "
                       "volume_thresh {} base_volume {} "
                       "pxoi {}/{} {}/{}",
                       LOG_, symbol_.contract, nano_to_string(md_time),
                       md_->volume, param.start_volume,
                       param.volume_thresh[param.stage-1], param.base_volume,
                       param.px_open, param.px_close, param.oi_open, param.oi_close);
            
        for (unsigned i=0; i<5; i++)
        {
            if (param.size[i]==0)
            {
                continue;
            }
            int64_t target_qty = (param.px_close > param.px_open ? param.size[i] : -param.size[i]);
            double target_px = (target_qty > 0 ? bid : ask);
            double profit_px = (target_qty > 0 ?
                                std::min(symbol_.max_price, target_px+symbol_.ticksize*param.take_profit[i]) :
                                std::max(symbol_.min_price, target_px-symbol_.ticksize*param.take_profit[i]));
            double loss_px = (target_qty > 0 ?
                              std::max(symbol_.min_price, target_px-symbol_.ticksize*param.stop_loss[i]) :
                              std::min(symbol_.max_price, target_px+symbol_.ticksize*param.stop_loss[i]));

            logger_t::warn("{} [INTRADAY_VOLUME] {} exch_time {} "
                           "bid {}@{} ask {}@{} {} SIGNAL "
                           "{}@{} profit_px {} loss_px {}",
                           LOG_, symbol_.contract, nano_to_string(md_time),
                           bid_qty, bid, ask_qty, ask,
                           (target_qty==0? "NO" : (target_qty>0)?"LONG":"SHORT"),
                           target_qty, target_px, profit_px, loss_px);
                
            uint64_t order_id =
                losswin_handler_->place_limit_order(md_time, target_qty, target_px, profit_px, loss_px);
            losswin_order_id_.push_back(order_id);
        }
        param.done = true;
    }

    //initialization for next check point
    param.start_volume = md_->volume;
    param.px_open = md_->lastprice;
    param.oi_open = md_->openinterest;
    param.oi_close = md_->openinterest;
    param.px_close = md_->lastprice;
    param.end_volume = md_->volume;
}


void regression_t::intraday_volume_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}


