/*
 * Copyrights (c) 2017 Ping Xu
 */

#include "regression_t.h"
#include "utils.h"
#include "../../time/utils.h"
#include "../../log/logger_t.h"
#include "protobuf/order_t.pb.h"
#include <time.h>
#include <thread>

using namespace ploutus::pricer::strategy;
using ploutus::log::logger_t;
using ploutus::pricer::strategy::is_valid;
using ploutus::pricer::strategy::get_mid_px;
using ploutus::pricer::strategy::get_weighted_px;
using ploutus::time::nano_to_string;
using ploutus::protobuf::place_order_t;
using std::isnan;
using std::thread;

void regression_t::fast_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    //conditions that we don't do any trades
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
            position.theo_position == 0)
        {
            logger_t::warn("{} unsubscribe all timestamp {}",
                           LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 &&
            position.theo_position == 0)
        {
            logger_t::verbose("{} contract {} timestamp {} "
                              "close all position curr {} theo {}",
                              LOG_, md_->contract, nano_to_string(md_time),
                              position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }
    if (position.theo_position!=0)
    {
        logger_t::erro("{} contract {} timestamp {} "
                       "skip trade logic due to theo pos {} last_order_time {}",
                       LOG_, md_->contract, nano_to_string(md_time),
                       position.theo_position,
                       nano_to_string(order_handler_->get_last_order_time()));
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

    std::thread (fast_trading_logic,
                 LOG_,
                 stat_,
                 symbol_,
                 param_.data.take,
                 &param_.signal_param.last_signal,
                 &param_.bigsig_param.bigsig,
                 md_,
                 shared_from_this()).detach();
    return;
}

void regression_t::fast_trading_logic(
    std::string LOG_,
    regression_stat_t stat_,
    symbol_info_t symbol_,
    take_param_t param,
    signal_stat_t * signal,
    bigsig_stat_t * bigsig,
    ploutus::signal::market_data_t * md_,
    std::shared_ptr<regression_t> strategy)
{
    uint64_t md_time = uint64_t(md_->timestamps.exchange);
    logger_t::info("{} before sleep md_timestamp {} signal_lastupdate {} signal_value {}",
                   LOG_, nano_to_string(md_time), nano_to_string(signal->lastupdate),
                   signal->signal_value);
    struct timespec tim, tim2;
    tim.tv_sec = 0;
    tim.tv_nsec = param.late_exec;
    if (nanosleep(&tim, &tim2) < 0)
    {
        logger_t::erro("{} nano sleep system call failed \n");
        return;
    }
    logger_t::info("{} after sleep md_timestamps{} signal_timestamps {} sig_val {}",
                   LOG_, nano_to_string(md_time), nano_to_string(signal->lastupdate),
                   signal->signal_value);

    if (isnan(signal->signal_value))
    {
        return;
    }

    int max_size = stat_.size;
    auto curr_pos = strategy->order_handler_->get_position().current_position;
    double tgt_px = get_mid_px(md_) + signal->signal_value * symbol_.ticksize;

    double buy_px   = floor((tgt_px - param.take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double short_px = ceil((tgt_px  + param.take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double cover_px = floor((tgt_px - param.low_take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double sell_px  = ceil((tgt_px  + param.low_take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;

    bool allow_buy   = (curr_pos < max_size && bigsig->bigsig_value >=0);
    bool allow_short = (curr_pos >-max_size && bigsig->bigsig_value <=0);
    bool allow_cover = (curr_pos < 0);
    bool allow_sell  = (curr_pos > 0);
    bool force_cover = (bigsig->bigsig_value > 0);
    bool force_sell  = (bigsig->bigsig_value < 0);

    int c_vol = -curr_pos;
    int b_vol = (curr_pos<=0) ? max_size : max_size-curr_pos;
    int s_vol = (curr_pos>=0) ?-max_size :-max_size-curr_pos;

    if (allow_cover)
    {
        if (force_cover)
        {
            strategy->order_handler_->smart_market_order(md_time, c_vol);
        }
        else
        {
            strategy->order_handler_->place_limit_order(md_time, c_vol, cover_px, place_order_t::IOC);
        }
    }
    else if (allow_sell)
    {
        if (force_sell)
        {
            strategy->order_handler_->smart_market_order(md_time, c_vol);
        }
        else
        {
            strategy->order_handler_->place_limit_order(md_time, c_vol, sell_px, place_order_t::IOC);
        }
    }

    if (allow_buy)
    {
        strategy->order_handler_->place_limit_order(md_time, b_vol, buy_px, place_order_t::IOC);
    }

    if (allow_short)
    {
        strategy->order_handler_->place_limit_order(md_time, s_vol, short_px, place_order_t::IOC);
    }

    logger_t::info("[fast_trading_logic] px_time {} mid_px {} "
                   "sig_time {} raw_val {} sig_val {} big_sig {} big_time {} "
                   "tgt_px {} take {} low_take {} "
                   "buy_px {} short_px {} cover_px {} sell_px {} "
                   "allow_buy {} allow_short {} allow_cover {} allow_sell {} "
                   "c_vol {} b_vol {} s_vol {}",
                   nano_to_string(md_time), get_mid_px(md_),
                   nano_to_string(signal->lastupdate), signal->raw_value, signal->signal_value,
                   bigsig->bigsig_value, nano_to_string(bigsig->bigsig_time),
                   tgt_px, param.take, param.low_take,
                   buy_px, short_px,cover_px, sell_px,
                   allow_buy, allow_short, allow_cover, allow_sell,
                   c_vol, b_vol, s_vol);
    
}

void regression_t::fast_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}

void regression_t::fast_signal_logic()
{
}
