/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t DAILY 参数初始化 — init_daily_param。
 *
 * 日频专用：ma5、volume_prev1/2、capital、fund_bias、take/low_take、stop_loss、pos、px_enter 等；
 * exec_time 固定 14:59:55；pos=0 时 stop_loss 置 NAN。
 */

#include "regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"


using ploutus::time::str2nano;
using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;

void regression_t::init_daily_param(const std::string & strategy, daily_param_t & param)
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



