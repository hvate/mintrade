/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifndef __PLOUTUS_EXCHANGE_MONITOR_T__
#define __PLOUTUS_EXCHANGE_MONITOR_T__

#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/receptor_i.h"

#include <set>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

namespace ploutus
{
    namespace exchange
    {
        class md_monitor_t
        {
        public:
            bool empty();
            std::vector<std::shared_ptr<i::receptor_i>> find_receptors(const std::string& instr);
            void register_receptor(const std::string& instr, const std::shared_ptr<i::receptor_i>& recptor);
            void unregister_receptor(const std::shared_ptr<i::receptor_i>& recptor, std::set<std::string>& unused_contracts);

        private:
            std::mutex mutex_;
            std::unordered_map<std::string, std::vector<std::shared_ptr<i::receptor_i>>> instr2receptors_;
        };
    }
}

#endif
