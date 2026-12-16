/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_console_t — 交互式/脚本化交易控制台（Tcon）。
 *
 * 两种用法：
 * - 仅 Td：place_order / cancel_order / query_order 直接发给 Td（或 Ts），回报回到 recv 打日志。
 * - Ss + Td：add_contract 为合约建 order_handler（ORDERHAND）或 order_handler + losswin（LOSSWIN）并订阅行情，
 *   之后 smart / gfd / 限价 / losswin 各类下单按合约路由到对应 handler。
 *
 * 平仓与换仓都是"先登记，行情到了再下"：
 * - place_flat_order：查持仓，每个有仓合约多、空两边各登记一笔平仓单（锁仓时两边都平）。
 * - change_position：两个合约各登记一笔市价单，volume 正买负卖。
 * 登记的单在该合约之后的行情上每笔 tick 发一笔，交给 losswin 市价下单；没成交完的部分 losswin 逐 tick 补单。
 *
 * 行情链路：订阅时挂的是 md_tap_t。Ss 的 ACK_MKT / PUB_MKT 先交给 handler，再通知控制台，
 * 所以控制台据此下单时 handler 手里已经是同一笔行情。
 *
 * 线程：mutex_ 只护合约表与登记的单；调 handler、Td、Ss 之前一律先放锁。
 * Td 在自己的锁里回调 ORD_STS、Ss 在 md 线程里推行情，持锁发单会和它们形成锁序环。
 */
#ifndef __PLOUTUS_CONSOLE_TRADER_T__
#define __PLOUTUS_CONSOLE_TRADER_T__

#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <deque>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>

namespace ploutus
{
    namespace types
    {
        struct market_data_t;
    } // namespace types

    namespace signal
    {
        class signal_server_t;
    } // namespace signal

    namespace pricer
    {
        namespace strategy
        {
            class order_handler_t;
            class losswin_handler_t;
        } // namespace strategy
    } // namespace pricer

    namespace console
    {
        /* 交易控制台：接收 Td 回报与查询结果，向 Python/C++ 脚本暴露发单 API。 */
        class td_console_t final : public i::receptor_i, public std::enable_shared_from_this<td_console_t>
        {
            public:
                /* add_contract 的 type。数值是 Python Tcon.LOSSWIN / Tcon.ORDERHANDLE 的约定，不能改。 */
                enum handle_type_t
                {
                    LOSSWIN = 0,     // order_handler + losswin：回报转给控制台打日志；可下 losswin 单、平仓、换仓
                    ORDERHAND = 1    // 只有 order_handler：smart / gfd / 限价单
                };

                /* 仅 Td。 */
                static std::shared_ptr<td_console_t> new_console(std::shared_ptr<i::sender_i> td);
                /* Ss + Td。 */
                static std::shared_ptr<td_console_t> new_console(std::shared_ptr<signal::signal_server_t> ss, std::shared_ptr<i::sender_i> td);

                /* Td 回报与查询结果：打日志。place_flat_order 之后到的第一份持仓结果用来登记平仓单。 */
                virtual void recv(const protobuf::msg_t& msg) override final;

                // ---- 直接发给 Td（两种用法都可用） ----
                void place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int oper = 0);
                /* 压测用：thread_num 个线程同时各发一笔 place_order。 */
                void multithread_place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int thread_num, int oper);
                void cancel_order(uint64_t local_id, const std::string& exchange_id = "");
                /* kind 见 query_order_t::type_t；结果回到 recv。 */
                void query_order(const std::string& contract, int kind);

                // ---- Ss + Td：按合约路由到 add_contract 建的 handler ----
                /* 建 handler 并订阅行情。已注册的合约保持原样；合约不在 symbol_list 里时不注册。type 见 handle_type_t。 */
                void add_contract(const std::string& contract, const std::string& tag, int type);
                /* 按盘口定价的 IOC：要等该合约来过行情、且对手方向有价。 */
                void smart_limit_order(const std::string& contract, int64_t volume);
                void smart_market_order(const std::string& contract, int64_t volume);
                void aggressive_limit_order(const std::string& contract, int64_t volume);
                /* 指定价格，不需要行情。 */
                void gfd_limit_order(const std::string& contract, int64_t volume, double price);
                void place_limit_order(const std::string& contract, int64_t volume, double price, int32_t time_cond);

                // ---- losswin（合约须以 LOSSWIN 注册） ----
                /* GFD 主单 + 止盈止损。要等 ACK_MKT：主单成交后 losswin 补止盈止损腿要用行情对象。 */
                void place_losswin_limit_order(const std::string& contract, int64_t volume, double target_price, double profit_px, double loss_px);
                /* 按盘口定价的 IOC 主单 + 止盈止损。 */
                void place_losswin_market_order(const std::string& contract, int64_t volume, double profit_px, double loss_px);
                /* 已有仓位 volume（成交价 filled_price），补止盈止损。 */
                void place_losswin_win_order(const std::string& contract, int64_t volume, double filled_price, double profit_px, double loss_px);
                /* 立即市价平掉已有仓位 volume（发 -volume），没成交完的部分 losswin 逐 tick 补单；loss_px 不参与。 */
                void place_losswin_loss_order(const std::string& contract, int64_t volume, double filled_price, double loss_px);

                // ---- 平仓 / 换仓 ----
                /* 查持仓后把所有有仓合约平掉（见文件头）。再次调用会丢掉还没发出的登记单，重新查。 */
                void place_flat_order();
                /* contract1 下 volume1、contract2 下 volume2 的市价单（正买负卖），在各自的行情上执行。 */
                void change_position(const std::string& contract1, int64_t volume1, const std::string& contract2, int64_t volume2);

            private:
                class md_tap_t;

                enum class md_state_t
                {
                    WAITING,    // 已订阅，ACK_MKT 还没到
                    ACCEPTED,   // ACK_MKT 接受
                    REJECTED    // ACK_MKT 拒绝：这个合约收不到行情
                };

                /* 下单前对行情的要求。 */
                enum class md_need_t
                {
                    NONE,   // 指定价格的单
                    ACK,    // handler 要有行情对象（losswin 补止盈止损腿要用，没有时会静默丢掉）
                    BOOK    // 按盘口定价：来过 tick，且下单方向的对手价有效
                };

                /* add_contract 为一个合约建的全套。 */
                struct contract_t
                {
                    std::shared_ptr<pricer::strategy::order_handler_t> order_handler;
                    std::shared_ptr<pricer::strategy::losswin_handler_t> losswin;   // ORDERHAND 时为空
                    std::shared_ptr<md_tap_t> tap;                                  // 订阅挂的 receptor；Ss 只存 weak_ptr，由这里持有
                    const types::market_data_t* md = nullptr;                       // ACK_MKT 给的行情对象，归 Ss 所有
                    md_state_t md_state = md_state_t::WAITING;
                    bool has_tick = false;                                          // ACK 之后来过 PUB_MKT
                    std::deque<int64_t> pending;                                    // 登记的平仓 / 换仓单（正买负卖）
                };

                /* 一次下单要用的 handler（放锁前从合约表里拷出来）。 */
                struct route_t
                {
                    std::shared_ptr<pricer::strategy::order_handler_t> order_handler;
                    std::shared_ptr<pricer::strategy::losswin_handler_t> losswin;
                };

                td_console_t(std::shared_ptr<signal::signal_server_t> ss, std::shared_ptr<i::sender_i> td);

                /* md_tap_t 在 handler 处理完 ACK_MKT / PUB_MKT 后调用；PUB_MKT 时执行一笔登记的单。 */
                void on_market_data(const std::string& contract, const protobuf::msg_t& msg);
                void on_position(const protobuf::query_position_t& position);
                /* 登记 volumes（替换该合约之前没发出的）；合约没注册时按 LOSSWIN 注册。 */
                void queue_market_orders(const std::string& contract, const std::vector<int64_t>& volumes, const std::string& tag);
                /* 找合约的 handler 并检查行情；找不到或行情不满足时打 WARN 返回 false。 */
                bool find_route(const std::string& contract, const char* what, bool need_losswin, md_need_t need, int64_t volume, route_t& route) const;
                bool require_ss(const char* what) const;
                static bool book_ready(const contract_t& entry, int64_t volume);

                const std::shared_ptr<i::sender_i> td_;
                const std::shared_ptr<signal::signal_server_t> ss_;   // 仅 Td 时为空
                mutable std::mutex mutex_;                            // 护下面两项；持锁时不调 handler / Td / Ss
                std::map<std::string, contract_t> contracts_;
                bool awaiting_flat_position_ = false;                 // place_flat_order 的持仓查询还没回来
        };
    } // namespace console
} // namespace ploutus

#endif
