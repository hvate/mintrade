/*
 * Copyrights (c) 2017 Ping Xu
 */

#include "regression_t.h"
#include "utils.h"
#include "../../time/utils.h"
#include "../../log/logger_t.h"
#include "protobuf/order_t.pb.h"
#include <cmath>
#include <algorithm>

using namespace ploutus::pricer::strategy;
using ploutus::log::logger_t;
using ploutus::pricer::strategy::is_valid;
using ploutus::pricer::strategy::get_mid_px;
using ploutus::time::nano_to_string;
using ploutus::time::nano_in_day;
using ploutus::protobuf::place_order_t;
using std::max;

static int64_t _get_target_qty(
    double px_enter,
    double capital,
    double multiplier,
    int64_t fund_bias,
    bool is_long)
{
    double size = std::floor((capital*0.01) / (px_enter*0.01*multiplier));
    if (size*px_enter*multiplier < 0.65*capital)
    {
        size = std::floor(capital*0.015/(px_enter*0.01*multiplier));
    }

    if ((fund_bias>0 && is_long) || (fund_bias<0 && !is_long))
    {
        size = std::abs(fund_bias)==1? size*1.2 : size*1.5;
    }
    else if ((fund_bias<0 && !is_long)|| (fund_bias>0 && is_long))
    {
        size = std::abs(fund_bias)==1? size*0.8 : size*0.5;
    }

    if (size <= 0.3)
    {
        return 0;
    }
    else
    {
        return is_long ? std::max((int)size, 1) : -std::max((int)size, 1);
    }
}

void regression_t::daily_plain_md_logic()
{
    daily_param_t & param = param_.data.daily;
    double last_px = md_->lastprice;
    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    double px_high = md_->highest_price;
    double px_low = md_->lowest_price;
    uint64_t md_time = uint64_t(md_->timestamps.exchange);
    
    logger_t::verbose("{} [DAILY_PLAIN_debug] exch_time {} md_time {}"
                      "high {} low {} last {} done {} "
                      "ex_in_day {} md_in_day {} is_day {}",
                      LOG_, nano_to_string(exch_time_), nano_to_string(md_time),
                      px_high, px_low, last_px, param.done,
                      nano_in_day(exch_time_), nano_in_day(param.exec_time),
                      trading_hours_.is_day_session(exch_time_));
    
    if (std::isnan(px_high) || std::isnan(px_low))
    {
        logger_t::erro("{} [DAILY_PLAIN] cannot find high_px/low_px", LOG_);
    }


    if (param.done)
    {
        return;
    }
    
    // stop loss short
    // if pos<0 and row['high']>=px_enter*(1+float(stop_loss)/100):
    if (param.pos<0 && px_high>=param.stop_loss
        && px_high<=md_->max_price && px_high>=md_->min_price)
    {
        logger_t::warn("{} [DAILY_PLAIN] stop_loss_short "
                       "px_pos {} px_enter {} px_high {} stop_loss {} ask {}",
                       LOG_, param.pos, param.px_enter,
                       px_high, param.stop_loss, ask);
        order_handler_->smart_market_order(exch_time_, -param.pos);
        param.px_exit = ask;
        param.stop_loss = NAN; //avoid stop_loss again after open
        print_param(param);
    }
    // stop loss long
    // if pos>0 and row['low']<=px_enter*(1-float(stop_loss)/100):
    else if (param.pos>0 && px_low<=param.stop_loss
             && px_low<=md_->max_price && px_low>=md_->min_price)
    {
        logger_t::warn("{} [DAILY_PLAIN] stop_loss_long "
                       "px_pos {} px_enter {} px_low {} stop_loss {} bid {}",
                       LOG_, param.pos, param.px_enter,
                       px_low, param.stop_loss, bid);
        order_handler_->smart_market_order(exch_time_, -param.pos);
        param.px_exit = bid;
        param.stop_loss = NAN; //avoid stop_loss again after open
        print_param(param);
    }

    if (nano_in_day(exch_time_)>=nano_in_day(param.exec_time)
        && trading_hours_.is_day_session(exch_time_))
    {
        logger_t::warn("{} [DAILY_PLAIN] md_time {} {} {}",
                       LOG_, nano_to_string(exch_time_),
                       nano_to_string(nano_in_day(exch_time_)),
                       nano_to_string(nano_in_day(param.exec_time)));
        daily_plain_trading_logic();
        param.done = true;
        print_param(param);
    }

}

void regression_t::daily_plain_trading_logic()
{
    daily_param_t & param = param_.data.daily;
    logger_t::warn("{} [DAILY_PLAIN] before_calc_score "
                   "pos {} score {}",
                   LOG_, param.pos, param.score);
    daily_plain_calc_score();

    double bid = md_->bid[0].price;
    double ask = md_->ask[0].price;
    int64_t trade_qty = 0;
    // open long or reverse long
    if (param.score>param.take && param.pos<=0)
    {
        int64_t target_qty = _get_target_qty(ask, param.capital, symbol_.multiplier, param.fund_bias, true);
        trade_qty = target_qty > 0 ? target_qty-param.pos : 0;
    }
    // open short or reverse short
    else if (param.score<-param.take && param.pos>=0)
    {
        int64_t target_qty = _get_target_qty(bid, param.capital, symbol_.multiplier, param.fund_bias, false);
        trade_qty = target_qty < 0 ? target_qty-param.pos : 0;
    }
    // flatten
    else if ((param.score<-param.low_take && param.pos>0)
             || (param.score>param.low_take && param.pos<0))
    {
        trade_qty = -param.pos;
    }
    logger_t::warn("{} [DAILY_PLAIN] after_calc_score "
                   "pos {} score {} bid {} ask {} "
                   "capital {} multiplier {} fund_bias {} trade_qty {}",
                   LOG_, param.pos, param.score, bid, ask,
                   param.capital, symbol_.multiplier, param.fund_bias, trade_qty);
    
    if (trade_qty!=0)
    {
        param.px_enter = (trade_qty>0 ? ask : bid);
        param.stop_loss = NAN; //avoid stop_loss again after open
        order_handler_->smart_market_order(exch_time_, trade_qty);
    }
    // summary
    //date symbol contract fund_bias strategy_file pos px_enter stop_price initial_cap
    logger_t::warn("{} [SUMMARY] {} {} {} {} {} {} {} {} {} {}",
                   LOG_, stat_.tradingday, symbol_.symbol, symbol_.contract,
                   param.fund_bias, stat_.strategy_name, param.pos+trade_qty,
                   param.px_enter, param.px_exit, param.capital, param.score);
}

void regression_t::daily_plain_calc_score()
{
    daily_param_t & param = param_.data.daily;
    uint64_t volume = md_->volume;
    double last_px = md_->lastprice;
    double px_open = md_->open_price;
    double px_high = md_->highest_price;
    double px_low = md_->lowest_price;
    if (std::isnan(px_open) || std::isnan(px_high) || std::isnan(px_low))
    {
        logger_t::erro("{} [DAILY_PLAIN] cannot find open_px", LOG_);
    }
    double ma5_ratio1 = last_px/param.ma5 -1;
    double ma5_ratio = (ma5_ratio1>0 ? -std::log(ma5_ratio1)/10 : std::log(-ma5_ratio1)/10);

    logger_t::warn("{} [DAILY_PLAIN] before_calc_score "
                   "last_px {} volume {} volume_prev1 {} volume_prev2 {} "
                   "ma5 {} ma5_ratio1 {} ma5_ratio {} "
                   "ma_ratio {} mr_ratio {} px_open {} px_high {} px_low {}",
                   LOG_, last_px, volume, param.volume_prev1, param.volume_prev2,
                   param.ma5, ma5_ratio1, ma5_ratio,
                   param.ma_ratio, param.mr_ratio, px_open, px_high, px_low);
    
    if (std::abs(ma5_ratio) < param.ma_ratio)
    {
        ma5_ratio = ma5_ratio/3;
    }

    //df_symbol['volume_ratio1']=(df_symbol['volume']+df_symbol['dvolume'])/df_symbol['volume_prev1']-1
    //df_symbol['volume_ratio2']=(df_symbol['volume_prev1']/df_symbol['volume_prev2']-1)*0.8
    //df_symbol['volume_ratio']=df_symbol['volume_ratio1']+df_symbol['volume_ratio2']
    double volume_ratio1 = (double)volume/(double)param.volume_prev1 - 1;
    double volume_ratio2 = ((double)param.volume_prev1/(double)param.volume_prev2 -1) * 0.8;
    if (volume_ratio1+volume_ratio2<param.volume_ratio)
    {
        param.volume_ratio = volume_ratio1+volume_ratio2;
    }
    
    double bar = (last_px/px_open-1)*2;
    if (bar>=0.04)
    {
        bar = 0.04;
    } else if (bar<=-0.04)
    {
        bar = -0.04;
    }
    if (bar<0 && px_high/param.ma5>1+param.mr_ratio)
    {
        ma5_ratio = -0.2;
    }
    else if (bar>0 && px_low/param.ma5<1-param.mr_ratio)
    {
        ma5_ratio = 0.2;
    }
    param.score = 0.0;
    if (ma5_ratio > 0)
    {
        param.score = ma5_ratio + param.volume_ratio + bar;
    }
    else if (ma5_ratio < 0)
    {
        param.score = ma5_ratio - param.volume_ratio + bar;
    }
    logger_t::warn("{} [DAILY_PLAIN] after_calc_score "
                   "volume_ratio1 {} volume_ratio2 {} volume_ratio {} "
                   "ma5_ratio1 {} ma5_ratio {} bar {} score {}",
                   LOG_, volume_ratio1, volume_ratio2, param.volume_ratio,
                   ma5_ratio1, ma5_ratio, bar, param.score);
    
}

void regression_t::daily_plain_result_logic(int64_t filled_volume, double filled_price)
{
    daily_param_t & param = param_.data.daily;
    auto position = order_handler_->get_position();
    logger_t::warn("{} [DAILY_PLAIN] pos {} target_qty {} filled_qty {} "
                   "filled_px {}",
                   LOG_, param.pos, position.theo_position, filled_volume, filled_price);

    param.pos += filled_volume;
    if (param.pos==0)
    {
        param.px_exit = filled_price;
    }
    else
    {
        param.px_enter = filled_price;
    }
    print_param(param);
}

