/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t INTRADAY_VOLUME 参数 — init_intraday_volume_param。
 *
 * volume_thresholds 与 checkpoints 一一对应（各 5 项）、stops_sizes 止盈止损档位、terminate。
 */

#include "regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

#include <stdexcept>

using namespace ploutus::pricer::strategy;

using ploutus::time::str2nano;
using ploutus::utils::strategy_parser_t;

void regression_t::init_intraday_volume_param(const std::string& strategy, intraday_volume_param_t& param)
{
    strategy_parser_t::require_param(strategy, "volume_thresholds");
    strategy_parser_t::require_param(strategy, "flat_time");
    strategy_parser_t::require_param(strategy, "stops_sizes");
    strategy_parser_t::require_param(strategy, "terminate");
    param.terminate = strategy_parser_t::get_uint64_param(strategy, "terminate");
    std::map<std::string, double> stop2size = strategy_parser_t::get_map_param(strategy, "stops_sizes");

    if (stop2size.empty() || stop2size.size() > 5)
    {
        PLOUTUS_LOGE("[Strategy {}] stops_sizes must have 1..5 entries, got {}", strategy, stop2size.size());
        throw std::runtime_error("intraday_volume: stops_sizes must have 1..5 entries");
    }
    for (unsigned int i = 0; i < 5; i++)
    {
        param.size[i] = 0;
        param.stop_loss[i] = 10000;
        param.take_profit[i] = 10000;
    }

    unsigned int i = 0;
    for (auto it : stop2size)
    {
        param.take_profit[i] = 10000;
        param.stop_loss[i] = std::stoi(it.first);
        param.size[i] = (int64_t)(it.second);
        i += 1;
    }

    param.open_volume = 0;
    if (strategy_parser_t::has_param(strategy, "open_volume"))
    {
        param.open_volume = strategy_parser_t::get_uint64_param(strategy, "open_volume");
    }

    param.base_volume = 0;
    if (strategy_parser_t::has_param(strategy, "base_volume"))
    {
        param.base_volume = strategy_parser_t::get_uint64_param(strategy, "base_volume");
    }

    param.px_open = NAN;
    param.px_close = NAN;
    param.oi_open = 0L;
    param.oi_close = 0L;
    param.stage = 0;

    param.open_volume_time = str2nano("09:00:00");
    if (strategy_parser_t::has_param(strategy, "open_volume_time"))
    {
        param.open_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "open_volume_time"));
    }

    param.base_volume_time = str2nano("09:30:00");
    if (strategy_parser_t::has_param(strategy, "base_volume_time"))
    {
        param.base_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "base_volume_time"));
    }
    param.base_volume_done = false;

    strategy_parser_t::require_param(strategy, "checkpoints");
    std::vector<std::string> check_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    std::map<std::string, double> volume_thresh = strategy_parser_t::get_map_param(strategy, "volume_thresholds");
    if (check_inputs.size() != 5 || volume_thresh.size() != 5)
    {
        PLOUTUS_LOGE("[Strategy {}] checkpoints/volume_thresholds must each have 5 entries, got {}/{}",
            strategy, check_inputs.size(), volume_thresh.size());
        throw std::runtime_error("intraday_volume: checkpoints and volume_thresholds must each have 5 entries");
    }

    for (unsigned int i = 0; i < 5; i++)
    {
        param.check_points[i] = str2nano(check_inputs.at(i));
        param.volume_thresh[i] = volume_thresh[check_inputs.at(i)];
    }
    param.start_volume = 0;
    param.end_volume = 0;
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.done = false;
}

