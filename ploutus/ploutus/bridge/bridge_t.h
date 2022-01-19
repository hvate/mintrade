/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_BRIDGE_BRIDGE_T__
#define __PLOUTUS_BRIDGE_BRIDGE_T__

#include "../pricer/strategy/regression_t.h"
#include "../exchange/td_sim_i.h"
#include "../protobuf/storage_t.h"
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
            bridge_t(const bridge_t &) = delete;
            bridge_t & operator = (const bridge_t &) = delete;
            virtual ~bridge_t() {}
            
            virtual void add_strategy(const std::string & strategy) = 0;
            virtual uint64_t run() = 0;
            void check_stat();
            double get_total_pnl();
            uint64_t get_lastupdate();
            int get_rejected_order();
            int get_filled_order();
            int get_cancel_qty();
            int get_filled_qty();
            using strat_t=ploutus::pricer::strategy::regression_t;
        private:
            void reset();
        protected:
            std::shared_ptr<ploutus::exchange::td_sim_i> td_;
            std::vector<std::shared_ptr<strat_t>> strats_;
        };
    }
}

#endif
