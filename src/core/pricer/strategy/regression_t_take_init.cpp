/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;

void regression_t::init_take_param(const std::string& strategy, take_param_t& param)
{
    assert(strategy_parser_t::has_param(strategy, "take") && strategy_parser_t::has_param(strategy, "low_take"));
    param.take     = strategy_parser_t::get_double_param(strategy, "take");
    param.low_take = strategy_parser_t::get_double_param(strategy, "low_take");

    if (strategy_parser_t::has_param(strategy, "late_exec"))
    {
        param.late_exec = strategy_parser_t::get_uint64_param(strategy, "late_exec");
    }
    else
    {
        param.late_exec = 450;
    }
}


