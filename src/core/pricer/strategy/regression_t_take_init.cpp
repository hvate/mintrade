/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t TAKE / FAST 参数初始化 — init_take_param。
 *
 * 调用时机：regression_t_initialization 按 exec_mode 解析 strategy_info.conf 后写入 param_.data.take。
 * 字段：take（建仓阈值 tick）、low_take（平仓阈值 tick）、late_exec（FAST 模式 nanosleep 延迟，默认 450ns）。
 */

#include "regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using ploutus::utils::strategy_parser_t;
using namespace ploutus::pricer::strategy;

/** 从 strategy 名读取 take/low_take；late_exec 缺省 450（供 fast_trading_logic 使用）。 */
void regression_t::init_take_param(const std::string& strategy, take_param_t& param)
{
    strategy_parser_t::require_param(strategy, "take");
    strategy_parser_t::require_param(strategy, "low_take");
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

