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

void regression_t::init_bar_interval_param(const string & strategy, bar_interval_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "take")
           && strategy_parser_t::has_param(strategy, "adjust")
           && strategy_parser_t::has_param(strategy, "stop_loss")
           && strategy_parser_t::has_param(strategy, "take_profit")
           && strategy_parser_t::has_param(strategy, "top_size")
           && strategy_parser_t::has_param(strategy, "checkpoints")
           && strategy_parser_t::has_param(strategy, "flat_time"));

    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.standardized = false;
    if (strategy_parser_t::has_param(strategy, "standardized"))
    {
        param.standardized = (strategy_parser_t::get_string_param(strategy, "standardized")=="true");
    }
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.top_size = strategy_parser_t::get_uint64_param(strategy, "top_size");
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    if (strategy_parser_t::has_param(strategy, "pos_thresh"))
    {
        param.pos_thresh = strategy_parser_t::get_double_param(strategy, "pos_thresh");
    }
    else
    {
        param.pos_thresh = 0.0001;
    }
    if (strategy_parser_t::has_param(strategy, "neg_thresh"))
    {
        param.neg_thresh = strategy_parser_t::get_double_param(strategy, "neg_thresh");
    }
    else
    {
        param.neg_thresh = -0.0001;
    }

    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    std::vector<std::string> checkpoint_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    init_checkpoints(param.checkpoints, checkpoint_inputs);

    param.position = 0;
    param.market_px = NAN;
}


