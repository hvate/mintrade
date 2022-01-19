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

void regression_t::init_daily_param(
    const string & strategy,
    daily_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "ma5")
           && strategy_parser_t::has_param(strategy, "mr_ratio")
           && strategy_parser_t::has_param(strategy, "ma_ratio")
           && strategy_parser_t::has_param(strategy, "volume_prev1")
           && strategy_parser_t::has_param(strategy, "volume_prev2")
           && strategy_parser_t::has_param(strategy, "volume_ratio")
           && strategy_parser_t::has_param(strategy, "take")
           && strategy_parser_t::has_param(strategy, "low_take")
           && strategy_parser_t::has_param(strategy, "capital")
           && strategy_parser_t::has_param(strategy, "stop_loss")
           && strategy_parser_t::has_param(strategy, "px_enter")
           && strategy_parser_t::has_param(strategy, "pos")
           && strategy_parser_t::has_param(strategy, "fund_bias"));

    param.ma5 = strategy_parser_t::get_double_param(strategy, "ma5");
    param.ma_ratio = strategy_parser_t::get_double_param(strategy, "ma_ratio");
    param.mr_ratio = strategy_parser_t::get_double_param(strategy, "mr_ratio");
    param.volume_prev1 = strategy_parser_t::get_uint64_param(strategy, "volume_prev1");
    param.volume_prev2 = strategy_parser_t::get_uint64_param(strategy, "volume_prev2");
    param.volume_ratio = strategy_parser_t::get_double_param(strategy, "volume_ratio");
    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.low_take = strategy_parser_t::get_double_param(strategy, "low_take");
    param.capital = strategy_parser_t::get_double_param(strategy, "capital");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.px_enter = strategy_parser_t::get_double_param(strategy, "px_enter");
    param.px_exit = NAN;
    param.score = NAN;
    param.pos = strategy_parser_t::get_int_param(strategy, "pos");
    if (param.pos == 0)
    {
        param.stop_loss = NAN;
    }
    param.fund_bias = strategy_parser_t::get_int_param(strategy, "fund_bias");
    param.exec_time = str2nano("14:59:55");
    param.done = false;
}



