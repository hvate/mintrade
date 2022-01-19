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

void regression_t::init_bartop_param(const string & strategy, bartop_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "take")
           && strategy_parser_t::has_param(strategy, "hl_ratio")
           && strategy_parser_t::has_param(strategy, "stop_loss")
           && strategy_parser_t::has_param(strategy, "take_profit")
           && strategy_parser_t::has_param(strategy, "top_size"));
    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.hl_ratio = strategy_parser_t::get_double_param(strategy, "hl_ratio");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.top_size = strategy_parser_t::get_uint64_param(strategy, "top_size");
}

