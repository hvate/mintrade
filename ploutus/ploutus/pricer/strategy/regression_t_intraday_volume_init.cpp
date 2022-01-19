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

void regression_t::init_intraday_volume_param(const string & strategy, intraday_volume_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "volume_thresholds")
           && strategy_parser_t::has_param(strategy, "flat_time")
           && strategy_parser_t::has_param(strategy, "stops_sizes")
           && strategy_parser_t::has_param(strategy, "terminate"));

    param.terminate = strategy_parser_t::get_uint64_param(strategy, "terminate");
    std::map<std::string, double> stop2size = strategy_parser_t::get_map_param(strategy, "stops_sizes");
    assert(stop2size.size()>0 && stop2size.size()<=5);
    for (unsigned i=0;i<5;i++)
    {
        param.take_profit[i] = 10000;
        param.stop_loss[i] = 10000;
        param.size[i] = 0;
    }
    unsigned i = 0;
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


    std::vector<std::string> check_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    std::map<std::string, double> volume_thresh = strategy_parser_t::get_map_param(strategy, "volume_thresholds");
    assert(check_inputs.size()==5 && volume_thresh.size()==5);
    for (unsigned i=0; i<5; i++)
    {
        param.check_points[i] = str2nano(check_inputs.at(i));
        param.volume_thresh[i] = volume_thresh[check_inputs.at(i)];
    }

    param.start_volume = 0;
    param.end_volume = 0;
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.done = false;
}

