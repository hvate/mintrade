/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_monitor_t 实现 — on_trade_done 记手续费，apply_fill_no_lock 按开平/加减仓分支更新均价与已实现盈亏。
 */

#include "position_monitor_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/symbol_parser_t.h"

using ploutus::utils::symbol_parser_t;
using namespace ploutus::pricer::strategy;

position_monitor_t::position_monitor_t(const std::string& contract, const std::string& commission_mode, double commission_rate, double ticksize, double multiplier)
  : ticksize_{ticksize},
    multiplier_{multiplier},
    contract_{contract},
    commission_rate_{commission_rate},
    commission_mode_fixed_{commission_mode == "fixed"}
{
}

position_monitor_t::position_monitor_t(const std::string& contract)
  : position_monitor_t(contract, symbol_parser_t::get_symbol(contract))
{
}

position_monitor_t::position_monitor_t(const std::string& contract, const std::string& symbol)
  : position_monitor_t(contract, symbol_parser_t::get_commission_mode(symbol), 
        symbol_parser_t::get_commission_rate(symbol), symbol_parser_t::get_ticksize(symbol), symbol_parser_t::get_multiplier(symbol))
{
    PLOUTUS_LOGI("[position_monitor] symbol {} contract {} commission_mode {} commission_rate {} ticksize {} multiplier {}",
        symbol, contract, symbol_parser_t::get_commission_mode(symbol), commission_rate_, ticksize_, multiplier_);
}

double position_monitor_t::calc_commission(int64_t volume, double price) const
{
    return (commission_mode_fixed_) ? commission_rate_ * std::abs(volume) : commission_rate_ * std::abs(volume) * price * multiplier_;
}

std::string position_monitor_t::commission_formula(int64_t volume, double price) const
{
    if (commission_mode_fixed_)
    {
        return fmt::format("{}*{}", commission_rate_, std::abs(volume));
    }
    return fmt::format("{}*{}*{}*{}", commission_rate_, std::abs(volume), price, multiplier_);
}

/** ORD_STS 终态：更新 current/theo 持仓、均价、已实现/浮动盈亏。 */
position_monitor_t::fill_fee_t position_monitor_t::on_trade_done(int64_t filled_volume, int64_t cancel_volume, double filled_price,
    double order_price)
{
    std::unique_lock<std::mutex> lock(mutex_);
    auto& pos = position_;
    pos.theo_position -= (filled_volume + cancel_volume);
    pos.theo_price = (pos.theo_position == 0) ? NAN : pos.theo_price;

    fill_fee_t fee;
    if (filled_volume != 0)
    {
        // 理论价取这笔成交所属委托的价格；theo_price 只是最近一笔下单价，多张单在途时对不上
        const double target_price = std::isfinite(order_price) && order_price > 0.0 ? order_price : filled_price;
        fee.commission = calc_commission(filled_volume, filled_price);
        fee.theo_commission = calc_commission(filled_volume, target_price);
        pos.total_commission += fee.commission;
        pos.total_theo_commission += fee.theo_commission;
        pos.total_volume += std::abs(filled_volume);
        apply_fill_no_lock(filled_volume, filled_price, target_price);
    }

    fee.total_commission = pos.total_commission;
    fee.total_theo_commission = pos.total_theo_commission;
    return fee;
}

void position_monitor_t::apply_fill_no_lock(const int64_t filled_volume, const double filled_price, const double target_price)
{
    auto* pos = &position_;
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
        pos->avg_filled_price = (filled_price * filled_volume + pos->avg_filled_price * pos->current_position) / (filled_volume + pos->current_position);
        pos->avg_target_price = (target_price * filled_volume + pos->avg_target_price * pos->current_position) / (filled_volume + pos->current_position);
        pos->current_position += filled_volume;
        return;
    }

    // different direction
    // offset position, update realized pnl
    // update remain position
    // avg_filled_price not change if abs(position().filled_volume()) > abs(filled_volume)
    // avg_filled_price is filled_price if abs(position().filled_volume()) < abs(filled_volume)
    // avg_filled_price is 0 if abs(position().filled_volume())==abs(filled_volume)
    double new_avg_filled;
    double new_avg_target;
    int64_t offset_position;
    if (std::abs(pos->current_position) > std::abs(filled_volume))
    {
        offset_position = filled_volume;
        new_avg_filled = pos->avg_filled_price;
        new_avg_target = pos->avg_target_price;
    }
    else if (std::abs(pos->current_position) < std::abs(filled_volume))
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

    pos->realized_pnl = round_to_tick_value(pos->realized_pnl - offset_position * (filled_price - pos->avg_filled_price) * multiplier_);
    pos->avg_filled_price = new_avg_filled;
    pos->theo_r_pnl = round_to_tick_value(pos->theo_r_pnl - offset_position * (target_price - pos->avg_target_price) * multiplier_);
    pos->avg_target_price = new_avg_target;
    pos->current_position += filled_volume;
    update_avg_slippage();
}

double position_monitor_t::round_to_tick_value(const double pnl) const
{
    return std::round(pnl / (ticksize_ * multiplier_)) * ticksize_ * multiplier_;
}

void position_monitor_t::log(const std::string& prefix)
{
    std::unique_lock<std::mutex> lock(mutex_);
    PLOUTUS_LOGI("[position_monitor] {} contract {} <'position': {}, 'theo_position': {}, 'theo_price': {}, 'avg_filled_price': {}, 'realized_pnl': {}"
        ", 'unrealized_pnl': {}, 'total_volume': {}, 'total_commission': {}, 'avg_target_price={}, 'theo_r_pnl': {}, 'theo_u_pnl': {}, 'avg_slippage': {}>",
        prefix, contract_, position_.current_position, position_.theo_position, position_.theo_price, position_.avg_filled_price, position_.realized_pnl, 
        position_.unrealized_pnl, position_.total_volume, position_.total_commission, position_.avg_target_price, position_.theo_r_pnl, position_.theo_u_pnl, position_.avg_slippage);
}

void position_monitor_t::on_order_placed(int64_t position, double price)
{
    std::unique_lock<std::mutex> lock(mutex_);
    position_.theo_position += position;
    position_.theo_price = position_.theo_position == 0 ? NAN : price;
}

void position_monitor_t::on_order_rejected(int64_t position)
{
    std::unique_lock<std::mutex> lock(mutex_);
    position_.theo_position -= position;
    position_.theo_price = position_.theo_position == 0 ? NAN : position_.theo_price;
}

bool position_monitor_t::adopt_position(const int64_t volume, const double filled_price)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (position_.current_position != 0 || position_.theo_position != 0 || !std::isfinite(filled_price) || filled_price <= 0.0)
    {
        return false;
    }
    // theo_position 是在途量（下单加、成交 / 撤单减），采纳的是已成交持仓，不动在途
    position_.current_position = volume;
    position_.avg_filled_price = filled_price;
    position_.avg_target_price = filled_price;
    return true;
}

void position_monitor_t::on_price_updated(double mid_px)
{
    std::unique_lock<std::mutex> lock(mutex_);
    position_.theo_u_pnl = 0;
    position_.unrealized_pnl = 0;
    if (position_.current_position == 0)
    {
        return;
    }

    position_.unrealized_pnl = position_.current_position * (mid_px - position_.avg_filled_price) * multiplier_;
    position_.theo_u_pnl = position_.current_position * (mid_px - position_.avg_target_price) * multiplier_;
    update_avg_slippage();
}

void position_monitor_t::update_avg_slippage()
{
    double denom = position_.total_volume * ticksize_ * multiplier_;
    position_.avg_slippage = (denom != 0) ? (position_.theo_r_pnl + position_.theo_u_pnl - position_.realized_pnl - position_.unrealized_pnl) / denom : 0.0;
}

position_monitor_t::position_t position_monitor_t::get_position() const
{
    std::unique_lock<std::mutex> lock(mutex_);
    return position_;
}

