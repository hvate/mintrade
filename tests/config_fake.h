/*
 * 2026 Hvate
 * All rights reserved.
 *
 * config_t — 单测用内存 JSON 配置 fixture（init_conf / init_conf_zero_risk）。
 */
#ifndef __FAKE_CONFIG_T__
#define __FAKE_CONFIG_T__

#include "conf/conf_t.h"

#include <boost/filesystem.hpp>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdio.h>
#include <string>
#include <type_traits>
#include <vector>

#include <catch.hpp>

using namespace std;
using namespace ploutus::conf;

namespace fake
{
    class config_t
    {
        public:
            static void _load_conf(const string& conf, const string& json)
            {
                auto tmpname = boost::filesystem::unique_path().string();
                {
                    ofstream ofs(tmpname);
                    ofs << json;
                }

                conf_t::add(conf, wstring(tmpname.begin(), tmpname.end()));
                remove(tmpname.c_str());
            }

            static void init_conf()
            {
                auto risk = R"(
                {
                    "total_margin": 123456,
                    "default_max_net_size": 100,
                    "default_max_size": 100,
                    "max_size": {
                        "rb": 22,
                        "rb1": 33
                    },
                    "max_net_size": {
                        "rb": 100,
                        "rb1": 100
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
                    },
                    "regression.smoke": {
                        "pricer_type": "NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.smoke.stale": {
                        "pricer_type": "NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "max_md_delay_ms": 3000,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.smoke.flat": {
                        "pricer_type": "NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "force_flat_seconds": 60,
                        "force_flat_times": ["14:57:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.stop.mr": {
                        "pricer_type": "NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.gfd.size2": {
                        "pricer_type": "NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 2,
                        "max_loss": 3000000.0,
                        "unrealized_max_loss": 1000000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.stop.top": {
                        "pricer_type": "NEXT_TICK_TOP",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "model_type": "delta",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "adjust": [0],
                        "stop_loss": 5,
                        "take_profit": 10,
                        "top_size": 3,
                        "sample_stime": "09:30:00",
                        "sample_etime": "09:30:10",
                        "flat_time": "15:00:00",
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.stop.bar": {
                        "pricer_type": "BAR_INTERVAL",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "model_type": "delta",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "adjust": [0],
                        "stop_loss": 5,
                        "take_profit": 10,
                        "top_size": 1,
                        "checkpoints": ["09:30:15"],
                        "flat_time": "15:00:00",
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.unknown_pricer": {
                        "pricer_type": "NO_SUCH_PRICER",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5
                    },
                    "regression.fast": {
                        "pricer_type": "EARLY_NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "late_exec": 100000000,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.fast_slow": {
                        "pricer_type": "EARLY_NEXT_TICK_MR",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "late_exec": 1200000000,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    },
                    "regression.same_tick": {
                        "pricer_type": "SAME_TICK_TAKER",
                        "trade_symbol": "rb",
                        "size": 1,
                        "max_loss": 3000.0,
                        "unrealized_max_loss": 1000.0,
                        "freeze_seconds": 300,
                        "take": 0.8,
                        "low_take": 0.4,
                        "model_type": "delta",
                        "big_sig_pos": 1.0,
                        "big_sig_neg": -1.0,
                        "big_sig_type": "fixed",
                        "stime": "09:00:00",
                        "etime": "15:00:00",
                        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
                        "exec_mode": "GFD_LIMIT",
                        "soft_alert": 10,
                        "hard_alert": 5,
                        "signals": {
                            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
                            "rb_tv_TYPE_5s": 0.3
                        }
                    }
                }
                )";
                _load_conf("strategy", strategy);
            }

            /** 同 init_conf，但 max_size / max_net_size 默认 0（Ts 风控会拒单） */
            static void init_conf_zero_risk()
            {
                init_conf();
                auto risk = R"(
                {
                    "total_margin": 123456,
                    "default_max_net_size": 0,
                    "default_max_size": 0,
                    "max_size": { "rb": 0 },
                    "max_net_size": { "rb": 0 },
                    "margin": { "rb": 0.14 }
                }
                )";
                _load_conf("risk", risk);
            }
    };
} // namespace fake

#endif
