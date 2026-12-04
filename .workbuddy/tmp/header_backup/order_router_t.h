/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_router_t.h — 回报路由：weak_ptr 表 + 锁外回调。
 */
#ifndef __PLOUTUS_OMS_ORDER_ROUTER_T__
#define __PLOUTUS_OMS_ORDER_ROUTER_T__

#include "conf/conf_t.h"
#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/utils/risk_parser_t.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <map>
#include <cstdint>
#include <cmath>
#include <mutex>
#include <vector>
#include <memory>
#include <string>
#include <cstdlib>
#include <utility>
#include <algorithm>

namespace ploutus
{
    namespace trade
    {
    using ploutus::conf::conf_t;
    using ploutus::i::receptor_i;
    using ploutus::protobuf::msg_t;
    using ploutus::utils::risk_parser_t;
    using ploutus::utils::symbol_parser_t;
    using ploutus::protobuf::place_order_t;
    using ploutus::protobuf::order_result_t;
    using ploutus::protobuf::query_position_t;
    using ploutus::protobuf::query_customercapital_t;

    /* ---------------- 链外路由 ---------------- */

    class order_router_t final
    {
        public:
            void add(const uint64_t id, const std::shared_ptr<receptor_i>& receptor)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                receptors_[id] = receptor;
            }

            bool has_receptor_for_test(const uint64_t id) const
            {
                std::unique_lock<std::mutex> lock(mutex_);
                return receptors_.find(id) != receptors_.end();
            }

            void remove(const uint64_t id)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                receptors_.erase(id);
            }

            void route(const order_result_t& result)
            {
                std::shared_ptr<receptor_i> receptor;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    const auto it = receptors_.find(result.local_id());
                    if (it != receptors_.end())
                    {
                        receptor = it->second.lock();
                    }

                    if (result.done())
                    {
                        receptors_.erase(result.local_id());
                    }
                }

                if (receptor)
                {
                    msg_t ack = { msg_t::ORD_STS, const_cast<order_result_t*>(&result) };
                    receptor->recv(ack);
                }
            }

        private:
            mutable std::mutex mutex_;
            std::map<uint64_t, std::weak_ptr<receptor_i>> receptors_;
    };

    } // namespace trade
} // namespace ploutus

#endif
