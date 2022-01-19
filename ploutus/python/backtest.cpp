/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */

#include <ploutus/bridge/regressionv3_t.h>
#include <ploutus/bridge/regression_fast_t.h>
#include <ploutus/bridge/bridge_t.h>
#include <ploutus/bridge/bridge_marketdata_t.h>
#include <ploutus/i/sender_i.h>
#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/utils/data_analyzer_t.h>
#include <memory>
#include <string>
#include <algorithm>
#include "export.h"

using namespace ploutus::bridge;
using namespace std;
using namespace ploutus::i;
using namespace ploutus::exchange;
using namespace ploutus::utils;

extern "C"
{
    C_MOD_API void del_data_analyzer(void * analyzer)
    {
        delete static_cast<data_analyzer_t*>(analyzer);
    }

    C_MOD_API void * new_data_analyzer(const char * filename,
                                       const char * stime,
                                       const char * etime)
    {
        return new data_analyzer_t(filename, stime, etime);
    }

    C_MOD_API bool reset_data_analyzer(void * analyzer,
                                       const char * filename,
                                       const char * stime,
                                       const char * etime)
    {
        return static_cast<data_analyzer_t*>(analyzer)->reset(filename, stime, etime);
    }

    C_MOD_API void print_stat(void * analyzer)
    {
        static_cast<data_analyzer_t*>(analyzer)->print_md_stat();
    }
    
    C_MOD_API double get_slippage(void * analyzer, const char * symbol)
    {
        return static_cast<data_analyzer_t*>(analyzer)->get_slippage(symbol);
    }

    C_MOD_API double get_buy_slippage(void * analyzer, const char * symbol)
    {
        return static_cast<data_analyzer_t*>(analyzer)->get_buy_slippage(symbol);
    }

    C_MOD_API double get_sell_slippage(void * analyzer, const char * symbol)
    {
        return static_cast<data_analyzer_t*>(analyzer)->get_sell_slippage(symbol);
    }

    C_MOD_API double get_delta_mean(void * analyzer, const char * symbol, int len)
    {
        return static_cast<data_analyzer_t*>(analyzer)->get_delta_mean(symbol, len);
    }

    C_MOD_API double get_delta_std(void * analyzer, const char * symbol, int len)
    {
        return static_cast<data_analyzer_t*>(analyzer)->get_delta_std(symbol, len);
    }

    C_MOD_API void del_bridge(void * bridge)
    {
        delete static_cast<bridge_t*>(bridge);
    }
    C_MOD_API double bridge_get_pnl(void * bridge)
    {
        return static_cast<bridge_t*>(bridge)->get_total_pnl();
    }
    C_MOD_API uint64_t bridge_get_lastupdate(void * bridge)
    {
        return static_cast<bridge_t*>(bridge)->get_lastupdate();
    }
    C_MOD_API int bridge_get_rejected_order(void * bridge)
    {
        return static_cast<bridge_t*>(bridge)->get_rejected_order();
    }
    C_MOD_API int bridge_get_filled_order(void * bridge)
    {
        return static_cast<bridge_t*>(bridge)->get_filled_order();
    }
    C_MOD_API int bridge_get_filled_qty(void * bridge)
    {
        return static_cast<bridge_t*>(bridge)->get_filled_qty();
    }
    C_MOD_API int bridge_get_cancel_qty(void * bridge)
    {
        return static_cast<bridge_t*>(bridge)->get_cancel_qty();
    }

    
    C_MOD_API void * new_bridge_marketdata(const char * inputfile, const char * tradingday, void * td)
    {
        assert(td);
        auto td_ = *(static_cast<shared_ptr<td_sim_i> *>(td));
        return new bridge_marketdata_t(inputfile, tradingday, td_);
    }
    C_MOD_API void bridge_marketdata_add_strategy(void * bridge, const char * strategy)
    {
        static_cast<bridge_marketdata_t*>(bridge)->add_strategy(strategy);
    }
    C_MOD_API int bridge_marketdata_run(void * bridge)
    {
        return static_cast<bridge_marketdata_t*>(bridge)->run();
    }
    
    
    
    C_MOD_API void del_regression_fast(void * strategy)
    {
        delete static_cast<regression_fast_t*>(strategy);
    }

    C_MOD_API void * new_regression_fast(const char * update_file, const char * tradingday, void * td)
    {
        assert(td);
        auto td_ = *(static_cast<shared_ptr<td_sim_i> *>(td));
        return new regression_fast_t(update_file, tradingday, td_);
    }

    C_MOD_API int regression_fast_run(void * strategy, const char * strategy_name, bool force_break)
    {
        return static_cast<regression_fast_t*>(strategy)->run(strategy_name, force_break);
    }

    C_MOD_API double regression_fast_get_pos_signal(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_pos_signal();
    }

    C_MOD_API double regression_fast_get_neg_signal(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_neg_signal();
    }
    
    C_MOD_API double regression_fast_get_pnl(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_total_pnl();
    }

    C_MOD_API uint64_t regression_fast_get_lastupdate(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_lastupdate();
    }

    C_MOD_API int regression_fast_get_rejected_order(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_rejected_order();
    }

    C_MOD_API int regression_fast_get_filled_order(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_filled_order();
    }

    C_MOD_API int regression_fast_get_filled_qty(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_filled_qty();
    }

    C_MOD_API int regression_fast_get_cancel_qty(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_cancel_qty();
    }

    C_MOD_API double regression_fast_get_slippage(void * strategy)
    {
        return static_cast<regression_fast_t*>(strategy)->get_slippage();
    }
    
    C_MOD_API void del_regression(void * strategy)
    {
        delete static_cast<regressionv3_t*>(strategy);
    }
    
    C_MOD_API void * new_regression(const char * name, const char * tradingday, void * td, void * ss)
    {
        assert(td && ss);
        auto td_ = *(static_cast<shared_ptr<td_sim_i> *>(td));
        auto ss_ = *(static_cast<shared_ptr<sender_i> *>(ss));
        return new regressionv3_t(name, tradingday, td_, ss_);
    }

    C_MOD_API double regression_get_pnl(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_total_pnl();
    }

    C_MOD_API uint64_t regression_get_lastupdate(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_lastupdate();
    }
    
    C_MOD_API int regression_get_rejected_order(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_rejected_order();
    }

    C_MOD_API int regression_get_filled_order(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_filled_order();
    }

    C_MOD_API int regression_get_filled_qty(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_filled_qty();
    }

    C_MOD_API int regression_get_cancel_qty(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_cancel_qty();
    }

    C_MOD_API double regression_get_slippage(void * strategy)
    {
        return static_cast<regressionv3_t*>(strategy)->get_slippage();
    }
}
