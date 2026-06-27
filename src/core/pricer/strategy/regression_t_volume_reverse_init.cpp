/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t VOLUME_REVERSE 参数 — init_volume_reverse_param。
 *
 * base_volume_time、checkpoints、volume_thresh、one_reverse、trade_logic(mean/px/std)、adjust 等。
 */

#include "utils.h"
#include "regression_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using ploutus::time::str2nano;
using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;


void regression_t::init_volume_reverse_param(const std::string& strategy, volume_reverse_param_t& param)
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

    param.base_volume = 0L;
    param.px_take = strategy_parser_t::get_double_param(strategy, "px_take");
    param.std_take = strategy_parser_t::get_double_param(strategy, "std_take");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.mean_take = strategy_parser_t::get_double_param(strategy, "mean_take");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.volume_thresh = strategy_parser_t::get_double_param(strategy, "volume_thresh");
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.one_reverse = (strategy_parser_t::get_string_param(strategy, "one_reverse") == "true");
    param.base_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "base_volume_time"));
    param.done = false;

    std::vector<double> adjust_inputs = strategy_parser_t::get_double_vec_param(strategy, "adjust");
    init_adjust(param.adjust, adjust_inputs);

    std::vector<std::string> checkpoint_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    init_checkpoints(param.checkpoints, checkpoint_inputs);

    param.trade_logic = volume_reverse_param_t::None;
    std::string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");

    if (trade_logic.find("mean") != std::string::npos)
    {
        param.trade_logic |= volume_reverse_param_t::Mean;
    }

    if (trade_logic.find("px") != std::string::npos)
    {
        param.trade_logic |= volume_reverse_param_t::Px;
    }

    if (trade_logic.find("std") != std::string::npos)
    {
        param.trade_logic |= volume_reverse_param_t::Std;
    }

    param.position = 0;
    param.end_px = NAN;
    param.start_px = NAN;
    param.end_volume = 0L;
    param.start_volume = 0L;
    param.start_checkpoint = false;
}


