/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_console_t — 交互式/脚本化交易控制台（Tcon）。
 * 职责：
 * - 仅 Td 模式：place_order / cancel_order / query_order 直连 Td sender
 * - Ss+Td 模式：add_contract 订阅行情，封装 order_handler_t / losswin_handler_t 发单
 * - place_flat_order：POS_STS 查仓 → PUB_MKT 驱动 losswin 止损平仓
 * - change_position：调用方传入目标量 → PUB_MKT 驱动 losswin 止损换仓
 * - recv：ACK_MKT 缓存行情；ORD_STS / 查询类回报日志
 * 线程契约：mutex_ 串行化 recv 与 flat_/change_/handler 等共享状态；multithread_place_order 同锁。
 */
#ifndef __PLOUTUS_CONSOLE_TRADER_T__
#define __PLOUTUS_CONSOLE_TRADER_T__

#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"
#include "types/market_data_t.h"
#include "ploutus/signal/signal_server_t.h"
#include "pricer/strategy/order_handler_t.h"
#include "pricer/strategy/losswin_handler_t.h"

#include <map>
#include <mutex>
#include <memory>
#include <string>

namespace ploutus
{
    namespace console
    {
        /**
        * 交易控制台：receptor_i，接收 Ss 行情与 Td 回报，向上层 Python/C++ 脚本暴露发单 API。
        * 两种构造：仅 Td（手工限价/撤单）或 Ss+Td（order_handler / losswin 链式发单）。
        */
        class td_console_t final : public i::receptor_i, public std::enable_shared_from_this<td_console_t>
        {
            public:
                static std::shared_ptr<td_console_t> new_console(std::shared_ptr<i::sender_i> trader);
                static std::shared_ptr<td_console_t> new_console(std::shared_ptr<ploutus::signal::signal_server_t> ss, std::shared_ptr<i::sender_i> trader);

            public:
                virtual void recv(const protobuf::msg_t& msg) override final;
                void cancel_order(uint64_t local_id, const std::string& exchange_id = "");
                void place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int oper = 0);
                void multithread_place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int thread_num, int oper);

            public:
                void smart_limit_order(std::string contract, int64_t volume);
                void smart_market_order(std::string contract, int64_t volume);
                void aggressive_limit_order(std::string contract, int64_t volume);
                void gfd_limit_order(std::string contract, int64_t volume, double price);
                void place_limit_order(std::string contract, int64_t volume, double price, int32_t time_cond);
                /**
                 * 注册合约：订阅行情并创建 handler。
                 * @param type ORDERHAND 使用 order_handler_t；LOSSWIN 使用 losswin_handler_t
                 */
                void add_contract(std::string contract, std::string tag, int type);

                /** 一键平仓：查持仓后 PUB_MKT 驱动 losswin 止损。 */
                void place_flat_order();
                /** 查询订单/持仓/深度等（kind 见 query_order_t::type_t）。 */
                void query_order(const std::string& query_str, const int& kind);
                /** losswin 市价 bracket 单。 */
                void place_losswin_market_order(std::string contract, int64_t volume, double profit_px, double loss_px);
                /** losswin 有仓止损单。 */
                void place_losswin_loss_order(std::string contract, int64_t volume, double filled_price, double loss_px);
                /** 双合约换仓：使用传入 volume，PUB_MKT 驱动 losswin 止损。 */
                void change_position(const std::string& str1, int64_t volume1, const std::string& str2, int64_t volume2);
                /** losswin 有仓止盈止损单。 */
                void place_losswin_win_order(std::string contract, int64_t volume, double filled_price, double profit_px, double loss_px);
                /** losswin 限价 bracket 单。 */
                void place_losswin_limit_order(std::string contract, int64_t volume, double target_price, double profit_px, double loss_px);

                struct flat_data_t
                {
                    int position;   // 待平仓位（手）
                    double price;   // 参考价；flat 下单用
                    bool done;      // 是否已进入 losswin 止损单流程
                };

                /** 换仓合约顺序：change_position(A,v1,B,v2) 中 A=LEFT，B=RIGHT。 */
                enum change_direct_t
                {
                    LEFT,
                    RIGHT
                };

                struct change_order_t
                {
                    int64_t volume;        // 换仓目标量（手）
                    change_direct_t dir;   // LEFT/RIGHT；双合约换仓顺序标记
                    bool done;             // 是否已进入 losswin 止损流程
                };

                enum handle_type_t
                {
                    LOSSWIN,
                    ORDERHAND
                };

            private:
                explicit td_console_t(std::shared_ptr<i::sender_i> td);
                td_console_t(std::shared_ptr<ploutus::signal::signal_server_t> ss, std::shared_ptr<i::sender_i> td);
                void flat_contract(std::string contract, double volume);
                void send_contract(std::string contract, std::shared_ptr<i::receptor_i> recv);
                /** 按 contract 查找 order_handler_t（order_handlers_ 或 losswins_ 链）。 */
                std::shared_ptr<ploutus::pricer::strategy::order_handler_t> order_handler_for(const std::string& contract);

            private:
                bool flat_{false};                                      // true 时 recv 驱动平仓流程；全部下止损单后 false
                bool change_{false};                                    // true 时 recv 驱动换仓流程
                std::shared_ptr<i::sender_i> td_;                       // 直连 Td sender（仅 td 模式）
                mutable std::recursive_mutex mutex_;                    // 保持recv串行化
                std::map<std::string, flat_data_t> flat_code_;          // 待平仓合约 → 仓位/价格
                std::map<std::string, change_order_t> change_orders_;   // 待换仓合约；订阅行情后执行
                std::shared_ptr<ploutus::signal::signal_server_t> ss_;  // 带 Ss 模式；订阅行情
                std::map<std::string, std::shared_ptr<ploutus::pricer::strategy::losswin_handler_t>> losswins_;      // 合约 → bracket 处理器
                std::map<std::string, std::shared_ptr<ploutus::types::market_data_t>> market_data_by_contract_;     // 合约 → ACK 行情副本
                std::map<std::string, std::shared_ptr<ploutus::pricer::strategy::order_handler_t>> order_handlers_;  // ORDERHAND 合约 → 发单器
        };
    } // namespace console
} // namespace ploutus

#endif
