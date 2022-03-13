/*
 * Copyright 2017 YanYun Tech Co., Ltd. 
 * All rights reserved.
 *
 * @authoer Ping Xu
 */

#ifndef __FAKE_CONFIG_T__
#define __FAKE_CONFIG_T__

#include "../conf/conf_t.h"
#include <string>
#include <sstream>
#include <fstream>
#include <cassert>
#include <type_traits>
#include <chrono>
#include <catch.hpp>
#include <vector>
#include <algorithm>
#include <iostream>
#include <cstdio>
#include <boost/filesystem.hpp>

using namespace ploutus::conf;
using namespace std;

namespace fake
{
    class config_t
    {
    public:
        static void _load_conf(const string & conf, const string & json)
        {
            auto tmpname = boost::filesystem::unique_path().native();
            {
                ofstream ofs(tmpname);
                ofs<<json;
            }
            conf_t::add(conf, wstring(tmpname.begin(), tmpname.end()));
            remove(tmpname.c_str());
        }

        static void init_conf()
        {
            auto risk = R"(
{
    "total_margin": 123456,
    "max_size": {
        "rb": 22,
        "rb1": 33
    },
    "margin": {
        "rb": 0.14,
        "rb1": 0.15
    }
}
)";
            _load_conf("risk", risk);


            auto symbol = R"(
{
    "rb": { 
        "symbol": "rb",
        "contract": "rb1705",
        "ticksize": 17,
        "multiplier": 19,
        "commission": 0.0000111,
        "mode": "percentage"
    },
    "rb1": {
        "symbol": "rb1",
        "contract": "rb1710",
        "ticksize": 23,
        "multiplier": 27,
        "commission": 2.222,
        "mode": "fixed"
    }
}
)";
            _load_conf("symbol", symbol);

            auto signal = R"(
{
    "rb_bv_DIFF_LINEAR_SHIFT_1s": {"pwr": "LINEAR", "name": "rb_bv_DIFF_LINEAR_SHIFT_1s", "len": 1, "mode": "SHIFT", "var": "bv", "calc": "DIFF", "type": "src", "port": "rb"},
    "rb_tv_PXDIFF_5s_SQRT": {"pwr": "SQRT", "name": "rb_tv_PXDIFF_5s_SQRT", "len": 5, "var": "tv", "calc": "PXDIFF", "type": "src", "port": "rb"}, 
    "rb_tv_TYPE_5s": {"name": "rb_tv_TYPE_5s", "len": 5, "var": "tv", "calc": "TYPE", "type": "src", "port": "rb"},
    "rb_bv_RATIO_LOG_SHIFT_5s": {"pwr": "LOG", "name": "rb_bv_RATIO_LOG_SHIFT_5s", "len": 5, "mode": "SHIFT", "var": "bv", "calc": "RATIO", "type": "src", "port": "rb"}
}
)";


            _load_conf("signal", signal);
            
            auto strategy = R"(
{
    "rb.1": {
        "unrealized_max_loss": 1000.0,
        "max_loss": 3000.0,
        "signals": {
            "rb_bv_DIFF_LOG_AVG_5s": 0.13440982337196594,
            "hc_vi_lastprice_30s_SHIFT_30s": 0.21927490201653266,
            "hc_tv_PXDIFF_40s_SQRT": 0.05869664442477676,
            "rb_return_lastprice_30s": -0.07728480290849953,
            "hc_tv_TYPE_5s": 0.2340733923531925,
            "rb_tv_PXDIFF_30s_SQRT": -0.0632268567455505,
            "rb_wd_lastprice_AVG_30s": 0.1080673600119958,
            "rb_vi_lastprice_30s_SHIFT_30s": 0.1128696806457015,
            "rb_tv_TYPE_2s": 0.1668013157344924
        },
        "low_take": 0.4,
        "take": 0.8,
        "model": "/shared/model_var/output_model/shfe_base_day/rb.model_config_rb_no_dce.json.20161124.20161130.1.model3",
        "size": 5.0,
        "trade_symbol": "rb",
        "freeze_seconds": 300,
        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"]
    },
    "rb.2": {
        "unrealized_max_loss": 20.0,
        "max_loss": 40.0,
        "stime": "09:30:00",
        "etime": "10:00:00",
        "size": 5
    }               
}
)";
            _load_conf("strategy", strategy);

            
        }

    };
}

#endif

    
