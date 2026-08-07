/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_manager_t — Trade Server 订单状态机装饰器：按 local_id 维护挂单生命周期与回报历史。
 *
 * 装饰 order_handler_i 链：pre_place_order 建 state_t，post_on_result 合并 FILLED/PARTIAL/CANCEL，
 * done 标记终态。供 strategy_manager 与 position_manager 查询在途单。详见 docs/TRADE_SERVER.md。
 */
#ifndef __PLOUTUS_OMS_ORDER_MANAGER_T__
#define __PLOUTUS_OMS_ORDER_MANAGER_T__

#include "order_handler_i.h"

#include <map>
#include <list>
#include <mutex>
#include <memory>

namespace ploutus
{
    namespace trade
    {
        /** id2state_ 键为 Ts 分配的 local_id（纳秒时间戳）。 */
        class order_manager_t final : public order_handler_i
        {
            private:
                explicit order_manager_t(const std::shared_ptr<order_handler_i>& decoratee);

            public:
                /** 装饰链末端 order_handler_i；构造后 id2state_ 为空。 */
                static std::shared_ptr<order_manager_t> new_order_manager(const std::shared_ptr<order_handler_i>& decoratee);
                ~order_manager_t(void);
                order_manager_t(const order_manager_t&) = delete;
                order_manager_t& operator = (const order_manager_t&) = delete;

                /** id2state_ 条目数；拒单回滚后不含已 erase 的 local_id。 */
                std::size_t tracked_order_count() const;
                bool has_tracked_order(const uint64_t local_id) const;

            private:
                /** 合并回报前钩子：按 id 查找 state，追加 order_results。 */
                virtual void pre_on_result(protobuf::order_result_t& result) override;

                /** 更新 filled/remain/cancel，done 时保留终态快照。 */
                virtual void post_on_result(protobuf::order_result_t& result) override;

                /** 新建 state_t 并写入 place_order 快照。 */
                virtual bool pre_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result) override;

                /** 下单失败时 erase state。 */
                virtual bool post_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result, const bool success) override;

            private:
                /**
                 * 单笔委托生命周期快照：place_order 原始请求 + 回报 list + 累计成交量。
                 * done==true 表示 FILLED/CANCEL/REJECT 终态。
                */
                struct state_t
                {
                    int64_t filled_volume;                                   // 累计成交量（手）
                    int64_t remain_volume;                                   // 剩余未成交量；终态为 0
                    int64_t cancel_volume;                                   // 累计撤单量
                    double  avg_filled_price;                                // 成交均价
                    bool    done;                                            // FILLED/CANCEL/REJECT 终态 latch
                    protobuf::place_order_t place_order;                     // pre_place_order 时的原始请求快照
                    std::list<protobuf::order_result_t> order_results;       // 按到达顺序的 ORD_STS 历史
                    std::shared_ptr<protobuf::cancel_order_t> cancel_order;  // 最近撤单请求（若有）
                };

            private:
                mutable std::mutex mutex_;
                std::map<uint64_t, state_t> id2state_;  // Ts local_id → 在途/终态委托状态机
        };
    }
}

#endif
