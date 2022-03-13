/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_BRIDGE_BRIDGE_T__
#define __PLOUTUS_BRIDGE_BRIDGE_T__

#include "src/ploutus/exchange/td_sim_i.h"
#include "src/ploutus/protobuf/storage_t.h"
#include "src/ploutus/pricer/strategy/regression_t.h"

#include <string>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace bridge
    {
        class bridge_t
        {
        public:
            bridge_t(std::shared_ptr<ploutus::exchange::td_sim_i> td);
            bridge_t(const bridge_t&) = delete;
            bridge_t& operator = (const bridge_t&) = delete;
            virtual ~bridge_t() {}
            
            int get_cancel_qty();
            int get_filled_qty();
            double get_total_pnl();
            int get_filled_order();
            int get_rejected_order();
            uint64_t get_lastupdate();
            virtual uint64_t run() = 0;
            virtual void add_strategy(const std::string& strategy) = 0;
            using strat_t = ploutus::pricer::strategy::regression_t;

        private:
            //void reset();

        protected:
            std::vector<std::shared_ptr<strat_t>> strats_;
            std::shared_ptr<ploutus::exchange::td_sim_i> td_;
        };
    }
}

#endif
