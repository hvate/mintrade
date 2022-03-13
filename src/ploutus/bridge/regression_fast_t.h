/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSION_FAST_T__
#define __PLOUTUS_BRIDGE_REGRESSION_FAST_T__

#include "src/ploutus/exchange/td_sim_i.h"
#include "src/ploutus/protobuf/storage_t.h"
#include "src/ploutus/pricer/strategy/regression_t.h"

#include <memory>
#include <string>

namespace ploutus
{
    namespace bridge
    {
        class regression_fast_t
        {
        public:
            regression_fast_t(const std::string& update_file, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td);
            regression_fast_t(const regression_fast_t&) = delete;
            regression_fast_t& operator = (const regression_fast_t&) = delete;
            ~regression_fast_t() = default;

        public:
            void check_stat();
            int get_cancel_qty();
            int get_filled_qty();
            double get_slippage();
            double get_total_pnl();
            int get_filled_order();
            double get_pos_signal();
            double get_neg_signal();
            int get_rejected_order();
            uint64_t get_lastupdate();
            uint64_t run(const std::string& strategy_name, bool force_break=false);

        private:
            void reset();
            class ss_t;
            using core_t=ploutus::pricer::strategy::regression_t;

        private:
            std::string tradingday_;
            std::shared_ptr<ss_t> ss_;
            std::shared_ptr<core_t> core_;
            std::shared_ptr<ploutus::exchange::td_sim_i> td_;
        };
    }
}

#endif
