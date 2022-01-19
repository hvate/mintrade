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
using ploutus::time::sec_to_nano;
using ploutus::time::nano_to_string;
using ploutus::time::nano_in_day;
using ploutus::time::nano_is_day;

void regression_t::bar_interval_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t local_time = md_->timestamps.dataserver;
    auto & param = param_.data.bar_interval;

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
        && std::isnan(param.market_px))
    {
        param.market_px = (md_->bid[0].price + md_->ask[0].price)/2;
        logger_t::warn("{} contract {} timestmap {} initialize market_px {}",
                       LOG_, md_->contract, nano_to_string(md_time), param.market_px);
    }
    
    auto & last_signal = param_.signal_param.last_signal;
    auto & cmpl_signal = param_.signal_param.cmpl_signal;
    logger_t::verbose("{} md_timestamp {} signal_timestamp {}",
                      LOG_, nano_to_string(md_time),
                      nano_to_string(last_signal.lastupdate));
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
        && param.checkpoints[0] > 0L
        && nano_in_day(md_time) >= nano_in_day(param.checkpoints[0]))
    {
        bar_interval_checkpoint_logic();
        for (uint64_t i=0; i<9; i++)
        {
            param.checkpoints[i] = param.checkpoints[i+1];
        }
        param.checkpoints[9] = 0L;
    }
}

void regression_t::bar_interval_checkpoint_logic()
{
    auto & param = param_.data.bar_interval;
    param.pos_signal = NAN;
    param.neg_signal = NAN;

    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    int64_t bid_qty = md_->bid[0].volume;
    int64_t ask_qty = md_->ask[0].volume;
    uint64_t md_time = md_->timestamps.exchange;

    double top_pos = NAN;
    double top_neg = NAN;
    double signal_value = 0.0;
    double current_px = (md_->bid[0].price + md_->ask[0].price)/2;
    if (param.standardized)
    {
        get_top_sample_std(sample_signals_, param.top_size, top_pos, top_neg, LOG_);
        if (top_pos==0 || top_neg ==0)
        {
            logger_t::erro("{} [bar_interval_checkpoint] ERROR: top_pos {} top_neg {}",
                           LOG_, top_pos, top_neg);
            return;
        }
        if (std::abs(top_pos)>std::abs(top_neg) && std::abs(top_pos) > 2)
        {
            signal_value = std::abs(top_pos)/std::abs(top_neg)-1;
        }
        if (std::abs(top_neg)>std::abs(top_pos) && std::abs(top_neg) > 2)
        {
            signal_value = -std::abs(top_neg)/std::abs(top_pos)+1;
        }
    }
    else
    {
        get_top_sample(sample_signals_, param.top_size, top_pos, top_neg, LOG_);
        if (top_pos==0 || top_neg ==0)
        {
            logger_t::erro("{} [bar_interval_checkpoint] ERROR: top_pos {} top_neg {}",
                           LOG_, top_pos, top_neg);
            return;
        }
        
        if (std::abs(top_pos)>std::abs(top_neg))
        {
            signal_value = std::abs(top_pos)/std::abs(top_neg)-1;
        }
        if (std::abs(top_neg)>std::abs(top_pos))
        {
            signal_value = -std::abs(top_neg)/std::abs(top_pos)+1;
        }
        
    }

    int64_t open_qty = 0;
    int64_t close_qty = 0;
    std::string signal_type = "NO";
    std::string action_type = "NOTHING";
    if (current_px>param.market_px+symbol_.ticksize
        && signal_value > -param.take)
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
    else if (current_px>param.market_px+symbol_.ticksize
             && signal_value <= -param.take
             && param.position > 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_LONG";
    }
    else if (current_px<param.market_px-symbol_.ticksize
             && signal_value >= param.take
             && param.position > 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_LONG";
    }
    else if (current_px<param.market_px-symbol_.ticksize
             && signal_value < param.take)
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
    else if (current_px<param.market_px-symbol_.ticksize
             && signal_value > param.take
             && param.position < 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_SHORT";
    }
    else if (current_px>param.market_px+symbol_.ticksize
             && signal_value <= -param.take
             && param.position < 0)
    {
        open_qty = 0;
        close_qty = -param.position;
        signal_type = "FLAT";
        action_type = "FLAT_SHORT";
    }

    logger_t::warn("{} [bar_interval_logic] {} exch_time {} pos/neg {}/{} "
                   "signal_val {} take {} prev_x {} current_px {} " 
                   "bid {}@{} ask {}@{} {} SIGNAL do {} "
                   "open_qty {} close_qty {} prev_pos {}",
                   LOG_, symbol_.contract,
                   nano_to_string(exch_time_), top_pos, top_neg,
                   signal_value, param.take, param.market_px, current_px,
                   bid_qty, bid, ask_qty, ask, signal_type, action_type,
                   open_qty, close_qty, param.position);

    if (close_qty != 0)
    {
        logger_t::info("{} [bar_interval_logic] exch_time {} "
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
        for (uint64_t i=0; i<5; i++)
        {
            double adjust = param.adjust[i];

            if (std::isnan(adjust))
            {
                continue;
            }

            double target_px;
            if (adjust >=0)
            {
                target_px = (open_qty>0 ?
                             ask - adjust*symbol_.ticksize :
                             bid + adjust*symbol_.ticksize);
            }
            else
            {
                target_px = (open_qty>0 ? ask : bid);
            }
            double profit_px = (open_qty>0 ?
                                target_px + symbol_.ticksize*param.take_profit :
                                target_px - symbol_.ticksize*param.take_profit);
            double loss_px = (open_qty>0 ?
                              target_px - symbol_.ticksize*param.stop_loss :
                              target_px + symbol_.ticksize*param.stop_loss);

            uint64_t id;
            if (adjust >=0)
            {
                id = losswin_handler_->place_limit_order(exch_time_, open_qty, target_px, profit_px, loss_px);
            }
            else
            {
                id = losswin_handler_->place_market_order(exch_time_, open_qty, profit_px, loss_px);
            }
            losswin_order_id_.push_back(id);

            logger_t::warn("{} [bar_interval_logic] exch_time {} "
                           "adjust {} local_id {} "
                           "{}@{} profit {} loss {}",
                           LOG_, nano_to_string(exch_time_),
                           adjust, id, open_qty,
                           target_px, profit_px, loss_px);
        }
    }
    param.position = param.position + close_qty + open_qty;
    param.market_px = current_px;
    sample_signals_.clear();
}

void regression_t::bar_interval_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}

void regression_t::bar_interval_log_pnl()
{
    losswin_handler_->log_summary(losswin_order_id_);
}
