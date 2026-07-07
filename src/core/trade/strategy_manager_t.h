/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_manager_t — 多策略路由：local_id → strategy receptor，ORD_STS 回传给对应 Pricer。
 *
 * Trade Server 链末端装饰器：pre_place_order 将策略 shared_ptr 登记到 strategies_[local_id]，
 * post_on_result 按 id 查找并 recv 回报。单 Ts 进程承载多 regression 实例。
 */
#ifndef __PLOUTUS_OMS_STRATEGY_MANAGER_T__
#define __PLOUTUS_OMS_STRATEGY_MANAGER_T__

#include "order_handler_i.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <mutex>
#include <memory>

namespace ploutus
{
    namespace trade
    {
        /**
        * 多策略路由装饰器：local_id → strategy receptor。
        * ORD_STS 在 pre_on_result 按 id 转发至对应 regression_t。
        */
        class strategy_manager_t final : public order_handler_i
        {
            private:
                explicit strategy_manager_t(const std::shared_ptr<order_handler_i>& handler);

            public:
                /** 工厂：包装内层 order_handler 链末端，负责 ORD_STS 路由。 */
                static std::shared_ptr<strategy_manager_t> new_strategy_manager(const std::shared_ptr<order_handler_i>& handler);

                /** 显式登记 local_id → strategy（Ts 在 place_order 通过后 add）。 */
                void add(const uint64_t id, const std::shared_ptr<i::receptor_i>& strategy);

                /** 单测：strategies_ 是否仍登记该 local_id。 */
                bool has_receptor_for_test(const uint64_t id);

            private:
                /** 终态回报后从 strategies_ 移除，避免 id 泄漏。 */
                void del(const uint64_t id);

                /** 按策略 local_id 查找 regression receptor；未找到返回空。 */
                std::shared_ptr<i::receptor_i> get(const uint64_t id);

                /** 转发 decoratee 前按 local_id 路由 ORD_STS 至策略。 */
                virtual void pre_on_result(protobuf::order_result_t& result) override;
                virtual void post_on_result(protobuf::order_result_t& result) override;

                /** 记录 order.logical_id 对应的 strategy receptor。 */
                virtual bool pre_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result) override;
                virtual bool post_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result, const bool success) override;

            private:
                std::recursive_mutex mutex_;
                std::map<uint64_t, std::shared_ptr<i::receptor_i>> strategies_;  // 策略 local_id → regression receptor；终态 del
        };
    }
}

#endif
