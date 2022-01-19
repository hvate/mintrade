/*
 * Copyrights (c) 2018 Ping Xu
 */

#include "regression_t.h"
#include "../../log/logger_t.h"
#include "../../utils/signal_parser_t.h"
#include "../../utils/symbol_parser_t.h"
#include "../../utils/strategy_parser_t.h"
#include "../../time/trading_hours_t.h"
#include "regression_stat_t.h"
#include "utils.h"
#include "../../time/utils.h"

using namespace ploutus::pricer::strategy;
using ploutus::log::logger_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::strategy_parser_t;
using ploutus::time::trading_hours_t;
using ploutus::pricer::strategy::symbol_info_t;
using ploutus::pricer::strategy::bigsig_param_t;
using ploutus::pricer::strategy::take_param_t;
using ploutus::pricer::strategy::swing_param_t;
using ploutus::pricer::strategy::daily_param_t;
using ploutus::pricer::strategy::regression_stat_t;
using ploutus::time::str2nano;

using std::string;

void regression_t::init_volume_bar_param(const string & strategy, volume_bar_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "mean_take")
           && strategy_parser_t::has_param(strategy, "px_take")
           && strategy_parser_t::has_param(strategy, "top_take")
           && strategy_parser_t::has_param(strategy, "topstd_take")
           && strategy_parser_t::has_param(strategy, "adjust")
           && strategy_parser_t::has_param(strategy, "stop_loss")
           && strategy_parser_t::has_param(strategy, "take_profit")
           && strategy_parser_t::has_param(strategy, "max_trades")
           && strategy_parser_t::has_param(strategy, "flat_time"));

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
    param.volume_thresh = strategy_parser_t::get_double_param(strategy, "volume_thresh");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.max_trades = strategy_parser_t::get_uint64_param(strategy, "max_trades");
    param.start_px = NAN;
    param.end_px = NAN;
    
    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    param.trade_logic = volume_bar_param_t::None;
    string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");
    if (trade_logic.find("mean")!=std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::Mean;
    }
    if (trade_logic.find("px")!=std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::Px;
    }
    if (trade_logic.find("std")!=std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::TopStd;
    }
    if (trade_logic.find("top")!=std::string::npos)
    {
        param.trade_logic |= volume_bar_param_t::Top;
    }
    
}

