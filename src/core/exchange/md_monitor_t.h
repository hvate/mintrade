/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_monitor_t — 行情订阅登记表：合约 → receptor 列表，供 Md 推送时分发 PUB_MKT。
 *
 * FTDC/bridge 行情路径使用；unregister 时收集无订阅者的合约供上层 UNS_SYM。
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
                /* 无任何合约订阅时为 true。 */
                bool empty();

                /* 返回 instr 的全部 receptor 副本（线程安全）。 */
                std::vector<std::shared_ptr<i::receptor_i>> find_receptors(const std::string& instr);

                /*
                 * 登记订阅者；同一 instr 可多个 receptor。
                 * 副作用：instr2receptors_[instr] push_back。
                 */
                void register_receptor(const std::string& instr, const std::shared_ptr<i::receptor_i>& receptor);

                /*
                 * 移除 receptor 在所有合约上的登记；
                 * @param unused_contracts 输出已无订阅者的合约，供上层 UNS_SYM。
                 */
                void unregister_receptor(const std::shared_ptr<i::receptor_i>& receptor, std::set<std::string>& unused_contracts);

            private:
                std::mutex mutex_;
                std::unordered_map<std::string, std::vector<std::shared_ptr<i::receptor_i>>> instr2receptors_;  // 合约 → PUB_MKT 订阅者列表
        };
    }
}

#endif
