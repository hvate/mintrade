/* 2016 Zhenyu Wu
 * All rights reserved.
 */

#ifndef __PLOUTUS_OMS_STRATEGY_MANAGER_T__
#define __PLOUTUS_OMS_STRATEGY_MANAGER_T__

#include "order_handler_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/protobuf/order_t.pb.h"

#include <map>
#include <mutex>
#include <memory>

namespace ploutus
{
    namespace trade
    {
        class strategy_manager_t final : public order_handler_i
        {
            private:
                strategy_manager_t(const std::shared_ptr<order_handler_i>& handler);

            public:
                void add(const uint64_t id, const std::shared_ptr<i::receptor_i>& strategy);
                static std::shared_ptr<strategy_manager_t> new_strategy_manager(const std::shared_ptr<order_handler_i>& handler);

            private:
                void del(const uint64_t id);
                std::shared_ptr<i::receptor_i> get(const uint64_t id);
                virtual void pre_on_result(protobuf::order_result_t& result) override;
                virtual void post_on_result(protobuf::order_result_t& result) override;
                virtual bool pre_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result) override;
                virtual bool post_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result, const bool success) override;

            private:
                std::recursive_mutex mutex_;
                std::map<uint64_t, std::shared_ptr<i::receptor_i>> strategies_;
        };
    }
}

#endif

