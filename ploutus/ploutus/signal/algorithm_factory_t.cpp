/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#include "algorithm_factory_t.h"
#include "../utils/signal_parser_t.h"
#include "../utils/symbol_parser_t.h"
#include "algorithm/bv_t.h"
#include "algorithm/rel_t.h"
#include "algorithm/ret_t.h"
#include "algorithm/tv_t.h"
#include "algorithm/vi_t.h"
#include "algorithm/wd_t.h"
#include "algorithm/dv_t.h"
#include "algorithm/ov_t.h"
#include "algorithm/do_t.h"
#include "algorithm/ts_t.h"
#include "algorithm/bd_t.h"
#include "algorithm/bo_t.h"
#include "protobuf/market_data_t.pb.h"

#include <functional>
#include <cmath>
#include <cassert>
#include <utility>

using namespace ploutus::signal;
using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using std::shared_ptr;
using std::string;
using std::function;
using std::sqrt;
using std::log;
using std::abs;
using std::pair;
using std::make_pair;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;

namespace
{
    pair<double, double> _type(
            double lastprice,
            double avg_px,
            double previous_mid_px,
            double vol_diff)
    {
        if (vol_diff == 0.0)
        {
            return make_pair(0.0, 0.0);
        }
        double weight = 0.0;
        if (avg_px > previous_mid_px)
        {
            weight = vol_diff;
        }
        else if (avg_px < previous_mid_px)
        {
            weight = -vol_diff;
        }
        return make_pair(weight, abs(weight));
    }

    pair<double, double> _pxdiff(
            double lastprice,
            double avg_px,
            double previous_mid_px,
            double vol_diff)
    {
        if (vol_diff == 0.0)
        {
            return make_pair(0.0, 0.0);
        }
        return make_pair(lastprice, avg_px);
    }

    double _ratio(double v1, double v2, double tick)
    {
        return v1 / v2 / tick;
    }

    double _diff(double v1, double v2, double tick)
    {
        return (v1 - v2) / tick;
    }

    double _linear(double v)
    {
        return v;
    }

    double _sqrt(double v)
    {
        return v < 0 ? -sqrt(-v) : sqrt(v);
    }

    double _log(double v)
    {
        if (v < 1 && v >= 0)
        {
            return 0.0;
        }
        else if (v > -1 && v <= 0)
        {
            return 0.0;
        }
        else
        {
            return v < 0 ? -log(-v) : log(v);
        }
    }

    double _log_sqrt(double v)
    {
        if (v==0.0)
        {
            return 0.0;
        }
        if (v < 1 && v >= 0)
        {
            return 0.0;
        }
        else if (v > -1 && v <= 0)
        {
            return 0.0;
        }
        else
        {
            return v < 0 ? -log(sqrt(-v)) : log(sqrt(v));
        }
    }
 
    double _linear_tv_pxdiff(double v1, double v2, double tick)
    {
        return _linear((v1-v2)/tick);
    }

    double _sqrt_tv_pxdiff(double v1, double v2, double tick)
    {
        return _sqrt((v1-v2)/tick);
    }

    double _log_sqrt_tv_pxdiff(double v1, double v2, double tick)
    {
        return _log_sqrt((v1-v2)/tick);
    }
  
    double _sqrt_tv_type(double v1, double v2, double tick)
    {
        if (v1==0.0)
        {
            return 0.0;
        }
        return _sqrt(v1/v2);
    }

    double _self(double newest, double, double, size_t)
    {
        return newest;
    }

    double _shift(double newest, double oldest, double, size_t)
    {
        return newest - oldest;
    }

    double _avg(double newest, double, double sum, size_t size)
    {
        return newest - sum / size;
    }

    double _lastprice(const market_data_t &md)
    {
        return md.lastprice();
    }

    double _mid(const market_data_t &md)
    {
        return (md.bid(0).price() + md.ask(0).price())/2;
    }

    field_func_t _get_field(const std::string & signal)
    {
        auto field = signal_parser_t::get_field(signal);
        if (field == "lastprice")
        {
            return _lastprice;
        }
        if (field == "mid")
        {
            return _mid;
        }
        assert(false);
        return field_func_t();
    }

    calc_func_t _get_calc(const std::string & signal)
    {
        auto calc = signal_parser_t::get_calc(signal);
        if (calc == "RATIO")
        {
            return _ratio;
        }
        if (calc == "DIFF")
        {
            return _diff;
        }
        assert(false);
        return calc_func_t();
    }

    weight_func_t _get_weight(const std::string & signal)
    {
        auto calc = signal_parser_t::get_calc(signal);
        if (calc == "TYPE")
        {
            return _type;
        }
        if (calc == "PXDIFF")
        {
            return _pxdiff;
        }
        assert(false);
        return weight_func_t();
    }

    tv_pwr_func_t _get_tv_pwr_from_calc(const std::string & signal)
    {
        auto calc = signal_parser_t::get_calc(signal);
        if (calc == "TYPE")
        {
            return _sqrt_tv_type;
        }
        if (calc == "PXDIFF")
        {
	    auto pwr = signal_parser_t::get_pwr(signal);
            if (pwr == "SQRT")
	    {
	        return _sqrt_tv_pxdiff;
	    }
	    if (pwr == "LOG")
	    {
	        return _log_sqrt_tv_pxdiff;
	    }
	    if (pwr == "LINEAR")
	    {
	        return _linear_tv_pxdiff;
	    }
        }
        assert(false);
        return tv_pwr_func_t();
    }

    pwr_func_t _get_pwr(const std::string & signal)
    {
        if (signal_parser_t::get_var(signal) == "rel")
        {
            return _log;
        }
        auto pwr = signal_parser_t::get_pwr(signal);
        if (pwr == "SQRT")
        {
            return _sqrt;
        }
        if (pwr == "LOG")
        {
            if (signal_parser_t::get_var(signal) == "bv" ||
                signal_parser_t::get_var(signal) == "bd")
            {
                return _log_sqrt;
            }
            else
            {
                return _log;
            }
        }
        if (pwr == "LINEAR")
        {
            return _linear;
        }
        assert(false);
        return pwr_func_t();
    }

    post_func_t _get_post(const std::string & signal)
    {
        auto mode = signal_parser_t::get_mode(signal);
        if (mode == "SELF")
        {
            return _self;
        }
        if (mode == "SHIFT")
        {
            return _shift;
        }
        if (mode == "AVG")
        {
            return _avg;
        }
        assert(false);
        return post_func_t();
    }
    
    size_t _get_keep_extra(const std::string & signal)
    {
        return (signal_parser_t::get_mode(signal) == "SHIFT" ? 1 : 0);
    }
}

shared_ptr<algorithm_i> algorithm_factory_t::create(
        const string & signal)
{
    if (signal_parser_t::get_var(signal) == "bv")
    {
        return shared_ptr<algorithm_i>(
                new bv_t(
                    _get_calc(signal),
                    _get_pwr(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "rel")
    {
        return shared_ptr<algorithm_i>(
                new rel_t(
                    symbol_parser_t::get_contract(signal_parser_t::get_port(signal)),
                    signal_parser_t::get_beta(signal),
                    signal_parser_t::get_len(signal),
                    _get_pwr(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal)),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_dep(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "return")
    {
         return shared_ptr<algorithm_i>(
                new ret_t(
                    _get_field(signal),
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "tv")
    {
        return shared_ptr<algorithm_i>(
                new tv_t(
                    _get_weight(signal),
                    _get_tv_pwr_from_calc(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_multiplier(signal_parser_t::get_port(signal)),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "vi")
    {
        return shared_ptr<algorithm_i>(
                new vi_t(
                    _get_field(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    signal_parser_t::get_std(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "wd")
    {
        return shared_ptr<algorithm_i>(
                new wd_t(
                    _get_field(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "dv")
    {
        return shared_ptr<algorithm_i>(
                new dv_t(
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "ov")
    {
        return shared_ptr<algorithm_i>(
                new ov_t(
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "do")
    {
        return shared_ptr<algorithm_i>(
                new do_t(
                    _log_sqrt,
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "ts")
    {
        return shared_ptr<algorithm_i>(
                new ts_t(
                    _get_field(signal),
                    _get_pwr(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "bd")
    {
        //bd always has "shift" as post_func, so keep_extra is alawys 1
        return shared_ptr<algorithm_i>(
                new bd_t(
                    _get_pwr(signal),
                    _shift,
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "bo")
    {
        return shared_ptr<algorithm_i>(
                new bo_t(
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    logger_t::erro("unknown var type {}", signal_parser_t::get_var(signal));
    assert(false);
    return shared_ptr<algorithm_i>();
}
