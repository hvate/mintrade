/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSIONV3_T__
#define __PLOUTUS_BRIDGE_REGRESSIONV3_T__

#include "../pricer/strategy/regression_t.h"
#include "../i/sender_i.h"
#include "../exchange/td_sim_i.h"
#include <string>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace bridge
    {
        class regressionv3_t
        {
        public:
            regressionv3_t(
                const std::string & strategy_name,
                const std::string & tradingday,
                std::shared_ptr<ploutus::exchange::td_sim_i> td,
                std::shared_ptr<ploutus::i::sender_i> ss);
            regressionv3_t(const regressionv3_t &) = delete;
            regressionv3_t & operator = (const regressionv3_t &) = delete;
            ~regressionv3_t() = default;

            double get_total_pnl();
            uint64_t get_lastupdate();
            int get_rejected_order();
            int get_filled_order();
            int get_cancel_qty();
            int get_filled_qty();
            double get_slippage();
        private:
            using core_t=pricer::strategy::regression_t;
        private:
            std::shared_ptr<ploutus::exchange::td_sim_i> td_;
            std::shared_ptr<core_t> core_;
        };
    }
}

#endif
