/*
 * 2026 Hvate
 * All rights reserved.
 */
#ifndef __PLOUTUS_BRIDGE_BRIDGE_T__
#define __PLOUTUS_BRIDGE_BRIDGE_T__

#include "ploutus/exchange/td_sim_i.h"
#include "pricer/strategy/regression_t.h"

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
            using strat_t = ploutus::pricer::strategy::regression_t;

        public:
            bridge_t(std::shared_ptr<ploutus::exchange::td_sim_i> td);
            bridge_t(const bridge_t&) = delete;
            bridge_t& operator = (const bridge_t&) = delete;
            virtual ~bridge_t() {}
            
            virtual void add_strategy(const std::string& strategy) = 0;
            virtual uint64_t run() = 0;
            double get_total_pnl();
            uint64_t get_lastupdate();
            int get_rejected_order();
            int get_filled_order();
            int get_cancel_qty();
            int get_filled_qty();

        private:
            //void reset();

        protected:
            std::vector<std::shared_ptr<strat_t>> strats_;
            std::shared_ptr<ploutus::exchange::td_sim_i> td_;
        };
    }
}

#endif
