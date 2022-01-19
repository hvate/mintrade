/*
 * Copyright 2017 YanYun Tech Co., Ltd. 
 * All rights reserved.
 * @author, Ping Xu
 */

#include "position_monitor_t.h"
#include "../../log/logger_t.h"
#include "../../utils/symbol_parser_t.h"
#include <cmath>

using namespace ploutus::pricer::strategy;

using std::string;
using std::abs;
using std::unique_lock;
using std::mutex;
using std::isnan;
using ploutus::log::logger_t;
using ploutus::utils::symbol_parser_t;

position_monitor_t::position_monitor_t(
        const string & contract,
        const string & commission_mode,
        double commission_rate,
        double ticksize,
        double multiplier):
    contract_{contract},
    commission_mode_fixed_{commission_mode == "fixed"},
    commission_rate_{commission_rate},
    ticksize_{ticksize},
    multiplier_{multiplier}
{
}

position_monitor_t::position_monitor_t(
        const string & contract):
    position_monitor_t(
            contract,
            symbol_parser_t::get_symbol(contract))
{
}

position_monitor_t::position_monitor_t(
        const string & contract,
        const string & symbol):
    position_monitor_t(
            contract,
            symbol_parser_t::get_commission_mode(symbol),
            symbol_parser_t::get_commission_rate(symbol),
	    symbol_parser_t::get_ticksize(symbol),
            symbol_parser_t::get_multiplier(symbol))
{
    logger_t::info("[Add new info] symbol {} contract {} "
                   "commission_mode {} commission_rate {} ticksize {} multiplier {}",
                   symbol,
                   contract,
                   symbol_parser_t::get_commission_mode(symbol),
                   commission_rate_,
                   ticksize_,
                   multiplier_);
}

double position_monitor_t::calc_commission(int64_t volume, double price)
{
    return (commission_mode_fixed_) ?
        commission_rate_ * abs(volume) :
        commission_rate_ * abs(volume) * price * multiplier_;
}

void position_monitor_t::on_trade_done(
    int64_t filled_volume,
    int64_t cancel_volume,
    double filled_price)
{
    unique_lock<mutex> lock(mutex_);
    auto pos = &position_;
    pos->theo_position -= (filled_volume + cancel_volume);
    pos->theo_price
        = (position_.theo_position == 0)
        ? NAN
        : pos->theo_price;

    if (filled_volume == 0)
    {
        return;
    }
    
    double target_price = pos->theo_price;
    if (isnan(target_price))
    {
        target_price = filled_price;
    }

    pos->total_commission += calc_commission(filled_volume, filled_price);
    pos->total_theo_commission += calc_commission(filled_volume, target_price);
    pos->total_volume += abs(filled_volume);
    // new position
    // add position,  realized pnl will not change
    if (pos->current_position == 0)
    {
        pos->current_position = filled_volume;
        pos->avg_filled_price = filled_price;
        pos->avg_target_price = target_price;
        return;
    }

    // same direction
    // add position, update avg_filled_price, realized pnl will not change
    if (filled_volume * pos->current_position > 0)
    {
        pos->avg_filled_price =
            (filled_price * filled_volume
             + pos->avg_filled_price * pos->current_position)
            / (filled_volume + pos->current_position);

        pos->avg_target_price =
            (target_price * filled_volume
             + pos->avg_target_price * pos->current_position)
            / (filled_volume + pos->current_position);
        pos->current_position += filled_volume;
        return;
    }

    // different direction
    // offset position, update realized pnl
    // update remain position
    // avg_filled_price not change if abs(position().filled_volume()) > abs(filled_volume)
    // avg_filled_price is filled_price if abs(position().filled_volume()) < abs(filled_volume)
    // avg_filled_price is 0 if abs(position().filled_volume())==abs(filled_volume)
    int64_t offset_position;
    double new_avg_filled;
    double new_avg_target;
    if (abs(pos->current_position) > abs(filled_volume))
    {
        offset_position = filled_volume;
        new_avg_filled = pos->avg_filled_price;
        new_avg_target = pos->avg_target_price;
    }
    else if (abs(pos->current_position) < abs(filled_volume))
    {
        offset_position = -pos->current_position;
        new_avg_filled = filled_price;
        new_avg_target = target_price;
    }
    else
    {
        offset_position = filled_volume;
        new_avg_filled = NAN;
        new_avg_target = NAN;
    }

    pos->realized_pnl -=
        offset_position
        * (filled_price - pos->avg_filled_price)
        * multiplier_;
    pos->realized_pnl =
        round(pos->realized_pnl / (ticksize_ * multiplier_))
        * ticksize_ * multiplier_;
    pos->avg_filled_price = new_avg_filled;

    pos->theo_r_pnl -=
        offset_position
        * (target_price - pos->avg_target_price)
        * multiplier_;
    pos->theo_r_pnl =
        round(pos->theo_r_pnl / (ticksize_ * multiplier_))
        * ticksize_ * multiplier_;
    pos->avg_target_price = new_avg_target;
    pos->current_position += filled_volume;
    update_avg_slippage();
}

void position_monitor_t::log(const string & prefix)
{
    unique_lock<mutex> lock(mutex_);
    logger_t::info("{} contract {} "
            "<'position': {} "
            ", 'theo_position': {}"
            ", 'theo_price': {}"
            ", 'avg_filled_price': {}"
            ", 'realized_pnl': {}"
            ", 'unrealized_pnl': {}"
            ", 'total_volume': {} "
            ", 'total_commission': {}"
            ", 'avg_target_price: {} "
            ", 'theo_r_pnl': {} "
            ", 'theo_u_pnl': {}"
            ", 'avg_slippage': {}>",
            prefix,
            contract_,
            position_.current_position,
            position_.theo_position,
            position_.theo_price,
            position_.avg_filled_price,
            position_.realized_pnl,
            position_.unrealized_pnl,
            position_.total_volume,
            position_.total_commission,
            position_.avg_target_price,
            position_.theo_r_pnl,
            position_.theo_u_pnl,
            position_.avg_slippage);
}

void position_monitor_t::on_order_placed(
        int64_t position, double price)
{
    unique_lock<mutex> lock(mutex_);
    position_.theo_position += position;
    position_.theo_price
        = position_.theo_position == 0
        ? NAN
        : price;
}

void position_monitor_t::on_order_rejected(int64_t position)
{
    unique_lock<mutex> lock(mutex_);
    position_.theo_position -= position;
    if (position_.theo_position==0)
    {
        position_.theo_price = NAN;
    }
}


void position_monitor_t::on_price_updated(double mid_px)
{
    unique_lock<mutex> lock(mutex_);
    position_.unrealized_pnl = 0;
    position_.theo_u_pnl = 0;
    if (position_.current_position == 0)
    {
        return;
    }

    position_.unrealized_pnl =
        position_.current_position
        * (mid_px - position_.avg_filled_price)
        * multiplier_;

    position_.theo_u_pnl =
        position_.current_position
        * (mid_px - position_.avg_target_price)
        * multiplier_;
    update_avg_slippage();
}

void position_monitor_t::update_avg_slippage()
{
    position_.avg_slippage =
        (position_.theo_r_pnl
         + position_.theo_u_pnl
         - position_.realized_pnl
         - position_.unrealized_pnl)
        / (position_.total_volume * ticksize_ * multiplier_);
}

position_monitor_t::position_t position_monitor_t::get_position() const
{
    unique_lock<mutex> lock(mutex_);
    return position_;
}
