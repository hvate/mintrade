/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t BARTOP 参数 — init_bartop_param：take、hl_ratio、stop_loss、take_profit、top_size。
 */

#include "regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;

void regression_t::init_bartop_param(const std::string& strategy, bartop_param_t& param)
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

