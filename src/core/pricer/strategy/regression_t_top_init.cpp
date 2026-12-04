/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t TOP 参数初始化 — init_top_param。
 *
 * 解析 sample_stime/etime、flat_time、take_profit/stop_loss/adjust、trade_logic（top/std/sum）、
 * check_points_flatten + volume_reverse_ratio、pos/neg_thresh 等 strategy_info.conf 字段。
 */

#include "utils.h"
#include "regression_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::utils::strategy_parser_t;
using ploutus::time::str2nano;

/** 解析 TOP 策略 conf；trade_logic 缺省时 standardized=true→Std，否则 Top。 */
void regression_t::init_top_param(const std::string& strategy, top_param_t& param)
{
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "adjust");
    strategy_parser_t::require_param(strategy, "stop_loss");
    strategy_parser_t::require_param(strategy, "take_profit");
    strategy_parser_t::require_param(strategy, "top_size");
    strategy_parser_t::require_param(strategy, "sample_stime");
    strategy_parser_t::require_param(strategy, "sample_etime");
    strategy_parser_t::require_param(strategy, "flat_time");

    param.take = strategy_parser_t::get_double_param(strategy, "take");

    // config can specify trade logic as "top", "std" or "sum"
    // if no trade logic is specified, use "std" when "standardized" is true,
    // otherwise use "top"
    param.trade_logic = top_param_t::None;
    if (strategy_parser_t::has_param(strategy, "trade_logic"))
    {
        std::string trade_logic = strategy_parser_t::get_string_param(strategy, "trade_logic");
        if (trade_logic.find("top") != std::string::npos)
        {
            param.trade_logic |= top_param_t::Top;
        }

        if (trade_logic.find("std") != std::string::npos)
        {
            param.trade_logic |= top_param_t::Std;
        }

        if (trade_logic.find("sum") != std::string::npos)
        {
            param.trade_logic |= top_param_t::StdSum;
        }
    }
    else
    {
        if (strategy_parser_t::has_param(strategy, "standardized"))
        {
            if (strategy_parser_t::get_string_param(strategy, "standardized") == "true")
            {
                param.trade_logic |= top_param_t::Std;
            }
            else
            {
                param.trade_logic |= top_param_t::Top;
            }
        }
        else
        {
            param.trade_logic |= top_param_t::Top;
        }
    }

    std::vector<std::string> check_points_flatten;
    param.volume_reverse_ratio = NAN;
    if (strategy_parser_t::has_param(strategy, "check_points_flatten"))
    {
        check_points_flatten = strategy_parser_t::get_str_vec_param(strategy, "check_points_flatten");
        param.volume_reverse_ratio = strategy_parser_t::get_double_param(strategy, "volume_reverse_ratio");
    }

    init_checkpoints(param.check_points_flatten, check_points_flatten);
        
    param.px_move = false;
    if (strategy_parser_t::has_param(strategy, "px_move"))
    {
        param.px_move = (strategy_parser_t::get_string_param(strategy, "px_move")=="true");
    }

    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.top_size = strategy_parser_t::get_uint64_param(strategy, "top_size");
    param.sample_stime = str2nano(strategy_parser_t::get_string_param(strategy, "sample_stime"));
    param.sample_etime = str2nano(strategy_parser_t::get_string_param(strategy, "sample_etime"));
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
    param.done = false;
    param.px_stime = NAN;

    param.start_volume = 0L;
    param.end_volume = 0L;
    param.base_volume = 0L;
    param.start_checkpoint = false;
}

