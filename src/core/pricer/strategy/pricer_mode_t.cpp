/*
 * 2026 Hvate
 * All rights reserved.
 *
 * pricer_mode_t 基类实现 — regression_t 状态的别名绑定、公共操作转发、按 pricer_type 建模式。
 */

#include "regression_t.h"
#include "pricer_mode_t.h"
#include "modes/pricer_modes.h"

#include <string>
#include <stdexcept>

using namespace ploutus::pricer::strategy;

std::unique_ptr<pricer_mode_t> pricer_mode_t::create(regression_stat_t::pricer_type_t type, regression_t& strategy)
{
    switch (type)
    {
        case regression_stat_t::SAME_TICK_PATS:       return std::make_unique<pats_mode_t>(strategy);
        case regression_stat_t::SAME_TICK_TAKER:      return std::make_unique<same_tick_mode_t>(strategy);
        case regression_stat_t::NEXT_TICK_MR:
        case regression_stat_t::NEXT_TICK_MR_BIG_SIG: return std::make_unique<take_mode_t>(strategy);
        case regression_stat_t::EARLY_NEXT_TICK_MR:   return std::make_unique<fast_mode_t>(strategy);
        case regression_stat_t::NEXT_TICK_SWING:      return std::make_unique<swing_mode_t>(strategy);
        case regression_stat_t::NEXT_TICK_TOP:        return std::make_unique<top_mode_t>(strategy);
        case regression_stat_t::BAR_TOP:              return std::make_unique<bartop_mode_t>(strategy);
        case regression_stat_t::DAILY_PLAIN:          return std::make_unique<daily_mode_t>(strategy);
        case regression_stat_t::BAR_INTERVAL:         return std::make_unique<bar_interval_mode_t>(strategy);
        case regression_stat_t::VOLUME_REVERSE:       return std::make_unique<volume_reverse_mode_t>(strategy);
        case regression_stat_t::VOLUME_BAR:           return std::make_unique<volume_bar_mode_t>(strategy);
        case regression_stat_t::INTRADAY_VOLUME:      return std::make_unique<intraday_volume_mode_t>(strategy);
    }
    throw std::runtime_error("pricer_mode_t::create: unknown pricer_type " + std::to_string(int(type)));
}

pricer_mode_t::pricer_mode_t(regression_t& strategy)
  : strategy_(strategy),
    param_(strategy.param_),
    tag_(strategy.tag_),
    symbol_(strategy.symbol_),
    stat_(strategy.stat_),
    strategy_mutex_(strategy.strategy_mutex_),
    snapshot_mutex_(strategy.snapshot_mutex_),
    order_handler_(strategy.order_handler_),
    losswin_handler_(strategy.losswin_handler_),
    exch_time_(strategy.exch_time_),
    bar_data_(strategy.bar_data_),
    market_data_(strategy.market_data_),
    sample_signals_(strategy.sample_signals_),
    losswin_order_id_(strategy.losswin_order_id_),
    trading_hours_(strategy.trading_hours_)
{
}

void pricer_mode_t::on_result(int64_t filled_volume, double filled_px)
{
    (void)filled_volume;
    (void)filled_px;
    update_trading_status();
}

void pricer_mode_t::update_trading_status()
{
    strategy_.update_trading_status();
}

void pricer_mode_t::close_all_position()
{
    strategy_.close_all_position();
}

void pricer_mode_t::stop()
{
    strategy_.stop();
}

bool pricer_mode_t::is_ready()
{
    return strategy_.is_ready();
}

void pricer_mode_t::update_bigsig(bigsig_param_t& bigsig_param, const signal_stat_t& signal)
{
    strategy_.update_bigsig(bigsig_param, signal);
}

std::shared_ptr<ploutus::i::receptor_i> pricer_mode_t::feed_receptor()
{
    return strategy_.feed_receptor();
}

void pricer_mode_t::unsubscribe_all(std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    strategy_.unsubscribe_all(receptor);
}

void pricer_mode_t::unsubscribe_signal(std::shared_ptr<ploutus::i::receptor_i> receptor)
{
    strategy_.unsubscribe_signal(receptor);
}

void pricer_mode_t::print_signal_param(const signal_param_t& param)
{
    strategy_.print_signal_param(param);
}

void pricer_mode_t::print_bigsig_param(const bigsig_param_t& param)
{
    strategy_.print_bigsig_param(param);
}
