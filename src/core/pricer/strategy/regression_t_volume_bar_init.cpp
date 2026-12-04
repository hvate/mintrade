/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t VOLUME_BAR 参数 — init_volume_bar_param。
 *
 * mean_take/px_take/topstd_take、volume_thresh、max_trades、trade_logic 位掩码、adjust 等。
 */

#include "utils.h"
#include "regression_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::time::str2nano;
using ploutus::utils::strategy_parser_t;

void regression_t::init_volume_bar_param(const std::string& strategy, volume_bar_param_t& param)
{
    strategy_parser_t::require_param(strategy, "mean_take");
    strategy_parser_t::require_param(strategy, "px_take");
    strategy_parser_t::require_param(strategy, "top_take");
    strategy_parser_t::require_param(strategy, "topstd_take");
    strategy_parser_t::require_param(strategy, "adjust");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "max_trades");
    strategy_parser_t::require_param(strategy, "flat_time");

    param.mean_take = strategy_parser_t::get_double_param(strategy, "mean_take");
    param.px_take = strategy_parser_t::get_double_param(strategy, "px_take");
    param.top_take = strategy_parser_t::get_double_param(strategy, "top_take");
    param.topstd_take = strategy_parser_t::get_double_param(strategy, "topstd_take");

    param.position = 0;
    param.night_volume = 0;
    param.current_volume = 0;

    if (strategy_parser_t::has_param(strategy, "night_volume"))
    {
        param.night_volume = strategy_parser_t::get_uint64_param(strategy, "night_volume");
    }

    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.max_trades = strategy_parser_t::get_uint64_param(strategy, "max_trades");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.volume_thresh = strategy_parser_t::get_double_param(strategy, "volume_thresh");
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.start_px = NAN;
    param.end_px = NAN;
    
    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    param.trade_logic = volume_bar_param_t::None;
    std::string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");
    if (trade_logic.find("mean") != std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::Mean;
    }

    if (trade_logic.find("px") != std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::Px;
    }

    if (trade_logic.find("std") != std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::TopStd;
    }

    if (trade_logic.find("top") != std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::Top;
    }
}

