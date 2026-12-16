/*
 * 2026 Hvate
 * All rights reserved.
 *
 * split_order_t.h — 反手拆单的父单：策略的一笔下单被规则链拆成几段（先平后开），每段是一笔子单。
 * 这里只管状态：记下各子单的累计量，把子单回报合成发给策略的父单回报。发单、撤单由 Ts 做。
 */
#ifndef __PLOUTUS_OMS_SPLIT_ORDER_T__
#define __PLOUTUS_OMS_SPLIT_ORDER_T__

#include "ploutus/trade/ledger/order_types_t.h"

#include "protobuf/order_t.pb.h"
#include "ploutus/interface/receptor_i.h"

#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <optional>

namespace ploutus
{
    namespace trade
    {
        class split_order_t final
        {
            public:
                struct leg_t
                {
                    uint64_t ts_id = 0;
                    place_order_t::direction_t direction = place_order_t::OPEN;
                    int64_t volume = 0;          // 带符号委托量
                    int64_t filled = 0;          // 累计成交（带符号）
                    int64_t canceled = 0;        // 累计撤单（带符号）
                    double  avg_filled_px = 0.0;
                    bool    done = false;
                    bool    rejected = false;    // 柜台拒单
                    order_result_t::reject_reason_t reason = order_result_t::NO_ERROR;
                };

                split_order_t(uint64_t parent_id, place_order_t order, std::weak_ptr<i::receptor_i> owner);

                void add_leg(uint64_t ts_id, const order_leg_t& leg);

                uint64_t parent_id() const { return parent_id_; }
                const place_order_t& order() const { return order_; }
                const std::vector<leg_t>& legs() const { return legs_; }
                bool owned_by(const std::shared_ptr<i::receptor_i>& owner) const;
                /* 所有子单都已结束 */
                bool done() const;
                /* 打日志用：方向:手数:子单号，逗号分隔 */
                std::string describe_legs() const;

                /*
                 * 一笔子单的回报（已经过账本校验）→ 要发给策略的父单回报；不用报时返回空：
                 *   - 累计量为各子单之和，均价按成交量加权，volume / cancel 是相对上一条父单回报的增量；
                 *   - 第一条报 ACCEPT，之后只在有成交或撤单增量时报 PARTIAL；
                 *   - 子单被拒而别的子单还挂着时不报，撤单量并进下一条；
                 *   - 子单全部结束：全被拒且没成交报 REJECT，全部成交报 FILLED，否则报 CANCEL；
                 *   - 子单拒撤：父单报 CANCEL_REJECTED，累计量用已报给策略的。
                 */
                std::optional<order_result_t> on_leg_report(uint64_t leg_id, const order_result_t& result);

            private:
                order_result_t report_header(const order_result_t& leg_report) const;
                /* 本次成交价：有逐笔价用逐笔价，否则由该子单成交均价的变化反推 */
                static double fill_price(const leg_t& leg, const order_result_t& result);

                uint64_t parent_id_ = 0;
                place_order_t order_;               // 策略的原始下单
                std::weak_ptr<i::receptor_i> owner_;
                std::vector<leg_t> legs_;
                int64_t reported_filled_ = 0;       // 已报给策略的累计成交
                int64_t reported_canceled_ = 0;     // 已报给策略的累计撤单
                bool    reported_ = false;          // 已给策略发过回报
        };
    } // namespace trade
} // namespace ploutus

#endif
