/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_rander_t — Ts 压测 / 单遍回放用的合成 Td。
 * 职责：
 * - send(PLC_ORD)：每单抽 u=uniform[0,1)，u<reject_ 拒单（NEW → REJECT），否则 u>=pass_ 撤单，其余放行
 * - 放行的单：没看行情的合约（没调 watch_market，或还没收到这个合约的 tick）发单即按委托价全部成交；
 *   看了行情的合约按买一卖一撮合：穿过对手价立即按对手价成交，不穿的 GFD 挂着、IOC 撤掉，
 *   挂着的 GFD 等行情走到委托价时按委托价成交
 * - send(ABT_ORD)：撤挂着的单；找不到（已成交、已撤或从没挂过）就不回
 * - 忽略 QUE_ORD / PRC_LMT
 * - seed 控制随机可复现；pass_=1 恒放行、pass_=0 恒撤单；reject_ 默认 0（不拒单），reject_=1 恒拒单
 * 线程契约：send 由一个线程串行调用（Ts 工作线程）；recv(PUB_MKT) 可以在行情线程上，挂单成交的回报从行情线程发出。
 *           内部状态由 mutex_ 保护，回调 receptor 时不持锁。
 * 详见 exchange/README.md §td_rander_t。
 */
#ifndef __PLOUTUS_EXCHANGE_TD_RANDER_T__
#define __PLOUTUS_EXCHANGE_TD_RANDER_T__

#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <mutex>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include <unordered_map>

namespace ploutus
{
    namespace exchange
    {
        /*
         * 随机成交/撤单仿真 Td：实现 sender_i，收到 PLC_ORD 后同步推送 ORD_STS；
         * 实现 receptor_i 接收行情，watch_market 之后按盘口撮合、挂单。
         * 用于 Ts 与策略联调时压测拒单 / 撤单 / 成交路径，以及 demo_historical_tick_replay 单遍回放；mkt.Ts 对 TdRander 跳过 init_query。
         *
         * 链路：Ts PLC_ORD → send → NEW → ACCEPT → FILLED|CANCEL（或挂着），或 NEW → REJECT → Ts（同线程同步回调）；
         *       Md PUB_MKT → recv → 挂单被穿过 → FILLED → Ts（行情线程回调）。
         */
        class td_rander_t : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<td_rander_t>
        {
            public:
                /*
                 * @param seed 随机种子；0 则 random_device 生成非零 seed 并打日志
                 * @param pass 放行概率 [0,1]；未被拒单时 uniform>=pass_ 最终 CANCEL，否则放行（成交或挂单）
                 * @param reject 拒单概率 [0,1]；uniform<reject_ 时 NEW 之后直接 REJECT（整单作撤）。
                 *               与 pass 共用同一次抽样，所以放行概率是 max(0, pass - reject)
                 */
                td_rander_t(unsigned int seed = 0, double pass = 1, double reject = 0);
                ~td_rander_t();
                /* PLC_ORD 合成回报；ABT_ORD 撤挂单；QUE_ORD / PRC_LMT 直接 return。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;
                /* PUB_MKT：更新该合约买一卖一，撮合挂单；ACK_MKT 等其余消息忽略。 */
                virtual void recv(const protobuf::msg_t& msg) override final;
                /*
                 * 向行情源订阅 contract（SUB_MKT，本对象作 receptor），之后这个合约按盘口撮合。
                 * 本对象须由 shared_ptr 持有。
                 */
                void watch_market(const std::shared_ptr<i::sender_i>& md, const std::string& contract);

            private:
                /* 一个合约的买一卖一；量为 0 表示这一侧没有挂单（如涨停时没有卖单）。 */
                struct book_t
                {
                    double bid = 0.0;
                    double ask = 0.0;
                    int64_t bid_volume = 0;
                    int64_t ask_volume = 0;
                };

                /* 挂着的 GFD 单：最近一次回报（ACCEPT）和下单时的 receptor。 */
                struct resting_t
                {
                    protobuf::order_result_t result;
                    std::shared_ptr<i::receptor_i> receptor;
                };

                /* 待发的一条回报；先在锁内攒好，放锁后再回调。 */
                struct report_t
                {
                    std::shared_ptr<i::receptor_i> receptor;
                    protobuf::order_result_t result;
                };

                /* 本单号：取本地纳秒时间，与上一个相同或更小时加 1，保证唯一。调用方持 mutex_。 */
                uint64_t next_id_nolock();
                /* 撤挂单：找到就移出挂单表并生成 CANCEL 回报。 */
                void cancel_resting(const protobuf::cancel_order_t& cancel);
                /* 把 result 改成全部成交：成交价和成交均价都是 price。 */
                static void set_filled(protobuf::order_result_t& result, double price);
                /* 把 result 改成剩余全部撤销。 */
                static void set_cancelled(protobuf::order_result_t& result);
                /* 依次回调；不持锁调用。 */
                static void deliver(std::vector<report_t>& reports);

            private:
                double pass_;                                    // 下单放行概率 [0,1]；低于则最终 CANCEL
                double reject_;                                  // 拒单概率 [0,1]；默认 0
                std::default_random_engine engine_;              // 可复现随机源（seed 构造参数）；只在 send 里用
                std::uniform_real_distribution<> dist_;          // [0,1) 均匀分布；与 pass_ 比较
                std::mutex mutex_;                               // 保护下面三项
                std::unordered_map<std::string, book_t> books_;  // 合约 → 最新买一卖一；只有收到过 tick 的合约才在表里
                std::map<uint64_t, resting_t> resting_;          // 本单号 → 挂着的 GFD 单
                uint64_t last_id_ = 0;                           // 上一个发出的本单号
        };
    }
}
#endif
