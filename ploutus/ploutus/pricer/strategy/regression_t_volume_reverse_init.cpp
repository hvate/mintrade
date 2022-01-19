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

void regression_t::init_volume_reverse_param(const string & strategy, volume_reverse_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "mean_take")
           && strategy_parser_t::has_param(strategy, "px_take")
           && strategy_parser_t::has_param(strategy, "std_take")
           && strategy_parser_t::has_param(strategy, "adjust")
           && strategy_parser_t::has_param(strategy, "stop_loss")
           && strategy_parser_t::has_param(strategy, "take_profit")
           && strategy_parser_t::has_param(strategy, "base_volume_time")
           && strategy_parser_t::has_param(strategy, "volume_thresh")
           && strategy_parser_t::has_param(strategy, "checkpoints")
           && strategy_parser_t::has_param(strategy, "flat_time")
           && strategy_parser_t::has_param(strategy, "trade_logic")
           && strategy_parser_t::has_param(strategy, "one_reverse"));
    param.mean_take = strategy_parser_t::get_double_param(strategy, "mean_take");
    param.px_take = strategy_parser_t::get_double_param(strategy, "px_take");
    param.std_take = strategy_parser_t::get_double_param(strategy, "std_take");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.base_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "base_volume_time"));
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.base_volume = 0L;
    param.volume_thresh = strategy_parser_t::get_double_param(strategy, "volume_thresh");
    param.one_reverse = (strategy_parser_t::get_string_param(strategy, "one_reverse")=="true");
    param.done = false;

    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    std::vector<std::string> checkpoint_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    init_checkpoints(param.checkpoints, checkpoint_inputs);

    param.trade_logic = volume_reverse_param_t::None;
    string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");
    if (trade_logic.find("mean")!=std::string::npos)
    {
        param.trade_logic |= volume_reverse_param_t::Mean;
    }
    if (trade_logic.find("px")!=std::string::npos)
    {
        param.trade_logic |= volume_reverse_param_t::Px;
    }
    if (trade_logic.find("std")!=std::string::npos)
    {
        param.trade_logic |= volume_reverse_param_t::Std;
    }
    param.start_volume = 0L;
    param.end_volume = 0L;
    param.start_px = NAN;
    param.end_px = NAN;
    param.start_checkpoint = false;
    param.position = 0;
}


