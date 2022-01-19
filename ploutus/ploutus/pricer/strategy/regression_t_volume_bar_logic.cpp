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
using ploutus::pricer::strategy::get_mean_signal;
using ploutus::pricer::strategy::get_px_signal;
using ploutus::pricer::strategy::get_std_signal;
using ploutus::time::sec_to_nano;
using ploutus::time::nano_to_string;
using ploutus::time::nano_in_day;
using ploutus::time::nano_is_day;
    
void regression_t::volume_bar_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    auto & param = param_.data.volume_bar;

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
        && param.current_volume==0L)
    {
        param.current_volume = md_->volume;
        logger_t::warn("{} contract {} timestmap {} initialize current_volume {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.current_volume);
    }
    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && param.night_volume==0L)
    {
        param.night_volume = md_->volume;
        logger_t::warn("{} contract {} timestmap {} initialize night_volume {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.night_volume);
    }
    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && std::isnan(param.start_px))
    {
        param.start_px = (md_->bid[0].price + md_->ask[0].price)/2;
        logger_t::warn("{} contract {} timestmap {} initialize start_px {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.start_px);
    }

    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && param.current_volume==0L)
    {
        param.current_volume = md_->volume;
        logger_t::warn("{} contract {} timestmap {} initialize current_volume {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.current_volume);
    }
    
    auto & last_signal = param_.signal_param.last_signal;
    auto & cmpl_signal = param_.signal_param.cmpl_signal;
    update_cmpl_signal(md_time, local_time, last_signal, cmpl_signal, param_.signal_param.use_exch_time, LOG_);

    if (stat_.time_status==regression_stat_t::TRADING_HOUR)
    {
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
    
    //checkpoint logic
    if (stat_.time_status==regression_stat_t::TRADING_HOUR
        && md_->volume > param.current_volume + param.night_volume*param.volume_thresh
        && param.max_trades > 0)
    {
        logger_t::warn("{} [volume_bar_checkpoint] exch_time {} "
                       "current_volume {} prev_volume {} "
                       "night_volume {} volume_thresh {} remain_trades {}",
                       LOG_, nano_to_string(md_time),
                       md_->volume, param.current_volume,
                       param.night_volume, param.volume_thresh, param.max_trades);
        
        param.max_trades -= 1;
        param.end_px = (md_->bid[0].price + md_->ask[0].price)/2;
        volume_bar_checkpoint_logic();
        sample_signals_.clear();

        param.start_px = (md_->bid[0].price + md_->ask[0].price)/2;
        param.current_volume = md_->volume;
    }
}

void regression_t::volume_bar_checkpoint_logic()
{
    auto & param = param_.data.volume_bar;
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    int64_t bid_qty = md_->bid[0].volume;
    int64_t ask_qty = md_->ask[0].volume;
    uint64_t md_time = md_->timestamps.exchange;

   
    int64_t mean_signal = 0;
    int64_t px_signal = 0;
    int64_t std_signal = 0;
    if ((param.trade_logic&volume_bar_param_t::Mean) != 0)
    {
        mean_signal = get_mean_signal(sample_signals_, param.mean_take, param.pos_signal, param.neg_signal, LOG_);
    }
    if ((param.trade_logic&volume_bar_param_t::Px) != 0)
    {
        px_signal = get_px_signal(param.start_px, param.end_px, param.px_take, LOG_);
    }
    if ((param.trade_logic&volume_bar_param_t::TopStd) != 0)
    {
        std_signal = get_std_signal(sample_signals_, param.topstd_take, param.pos_signal, param.neg_signal, 0, 0, true, true, LOG_);
    }
    int64_t signal = mean_signal + px_signal + std_signal;
        
    int64_t open_qty = 0;
    int64_t close_qty = 0;
    std::string signal_type = "NO";
    std::string action_type = "NOTHING";
    if (signal > 0)
    {
        open_qty = (param.position>0 ? 0: stat_.size);
        close_qty = (param.position<0 ? -param.position : 0);
        signal_type = "LONG";
        if (open_qty != 0 && close_qty==0)
        {
            action_type = "OPEN_LONG";
        }
        else if (open_qty != 0 && close_qty != 0)
        {
            action_type = "REVERSE_LONG";
        }
    }
    else if (signal < 0)
    {
        open_qty = (param.position<0 ? 0 : -stat_.size);
        close_qty = (param.position>0 ? -param.position : 0);
        signal_type = "SHORT";
        if (open_qty != 0 && close_qty==0)
        {
            action_type = "OPEN_SHORT";
        }
        else if (open_qty != 0 && close_qty != 0)
        {
            action_type = "REVERSE_SHORT";
        }
    }

    logger_t::warn("{} [volume_bar_logic] {} exch_time {} "
                   "signal {} mean_signal {} px_signal {} std_signal {} " 
                   "bid {}@{} ask {}@{} {} SIGNAL do {} "
                   "open_qty {} close_qty {} prev_pos {}",
                   LOG_, symbol_.contract, nano_to_string(exch_time_),
                   signal, mean_signal, px_signal, std_signal, 
                   bid_qty, bid, ask_qty, ask, signal_type, action_type,
                   open_qty, close_qty, param.position);

    if (close_qty != 0)
    {
        logger_t::info("{} [volume_bar_logic] exch_time {} "
                       "FLATTEN prev POSITION {} ",
                       LOG_, nano_to_string(exch_time_),
                       (param.position==0? "NO" : (param.position>0?"LONG":"SHORT")));
        for (std::vector<uint64_t>::iterator it=losswin_order_id_.begin();
             it!=losswin_order_id_.end();
             )
        {
            losswin_handler_->stop_order(*it);
            it = losswin_order_id_.erase(it);
        }
    }

    if (open_qty != 0)
    {
        losswin_handler_->place_adjust_orders(
            exch_time_,
            open_qty,
            open_qty>0? ask : bid,
            param.take_profit,
            param.stop_loss,
            symbol_.ticksize,
            param.adjust,
            losswin_order_id_,
            LOG_);

    }
    param.position = param.position + close_qty + open_qty;
    if (param.position != 0)
    {
        param.done = true;
    }
}

void regression_t::volume_bar_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}

void regression_t::volume_bar_log_pnl()
{
    losswin_handler_->log_summary(losswin_order_id_);
}
