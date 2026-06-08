/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifndef __PLOUTUS_BRIDGE_BRIDGE_MARKETDATA_T__
#define __PLOUTUS_BRIDGE_BRIDGE_MARKETDATA_T__

#include "bridge_t.h"

using ploutus::exchange::td_sim_i;

namespace ploutus
{
    namespace bridge
    {
        class bridge_marketdata_t : public bridge_t
        {
        public:
            bridge_marketdata_t(const std::string& inputfile, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td);
            bridge_marketdata_t(const bridge_marketdata_t&) = delete;
            bridge_marketdata_t& operator = (const bridge_marketdata_t&) = delete;
            ~bridge_marketdata_t() = default;

            virtual uint64_t run() override final;
            virtual void add_strategy(const std::string& strategy) override final;

        private:
            class ss_t;

        private:
            std::string tradingday_;
            std::shared_ptr<ss_t> ss_;
        };
    }
}

#endif
