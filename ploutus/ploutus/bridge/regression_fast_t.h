/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSION_FAST_T__
#define __PLOUTUS_BRIDGE_REGRESSION_FAST_T__

#include "../pricer/strategy/regression_t.h"
#include "../exchange/td_sim_i.h"
#include "../protobuf/storage_t.h"
#include <string>
#include <memory>

namespace ploutus
{
    namespace bridge
    {
        class regression_fast_t
        {
        public:
            regression_fast_t(
                const std::string & update_file,
                const std::string & tradingday,
                std::shared_ptr<ploutus::exchange::td_sim_i> td);
            regression_fast_t(const regression_fast_t &) = delete;
            regression_fast_t & operator = (const regression_fast_t &) = delete;
            ~regression_fast_t() = default;

            uint64_t run(const std::string & strategy_name, bool force_break=false);
            void check_stat();
            double get_total_pnl();
            uint64_t get_lastupdate();
            int get_rejected_order();
            int get_filled_order();
            int get_cancel_qty();
            int get_filled_qty();
            double get_slippage();
            double get_pos_signal();
            double get_neg_signal();
        private:
            void reset();
            class ss_t;
            using core_t=ploutus::pricer::strategy::regression_t;
        private:
            std::shared_ptr<ss_t> ss_;
            std::shared_ptr<ploutus::exchange::td_sim_i> td_;
            std::shared_ptr<core_t> core_;
            std::string tradingday_;
        };
    }
}

#endif
