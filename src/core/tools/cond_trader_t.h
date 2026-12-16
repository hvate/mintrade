/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cond_trader_t — 行情触发条件单：最新价满足条件时下一笔限价单，并跟踪其回报。
 *
 * 参数约定（Python: prc.CondTrader(md, ts, instr, price_cond, volume, trade_price, mode)）：
 *   price_cond   触发条件，">3800" / ">=3800" / "<3800" / "<=3800"，按最新价比较
 *   trade_price  委托价：具体数值；"U" 涨停价 / "L" 跌停价 / "S" 按买卖方向取涨停（买）或跌停（卖）；
 *                空串表示以触发价委托。涨跌停未知时退而用对手一档价，仍未知则等待下一笔行情
 *   mode         首字符 B 买 / S 卖；其后可选：I 立即下单（不等条件），
 *                O 开仓 / C 平仓 / T 平今 / Y 平昨。未指定开平时买为开仓、卖为平今
 *
 * 委托必须经 Ts（trade_server_t 或其上的 self_trader_t），由 Ts 风控；
 * 开平方向最终由 Ts direction_rule 决定，仅 risk.conf close_order=10 时采用此处指定的方向。
 */
#ifndef __PLOUTUS_PRICER_COND_TRADER_T__
#define __PLOUTUS_PRICER_COND_TRADER_T__

#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <mutex>
#include <atomic>
#include <string>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace pricer
    {
        class cond_trader_t : public i::receptor_i, public std::enable_shared_from_this<cond_trader_t>
        {
            public:
                /* 条件单生命周期状态；数值对 Python 公开，只可追加。 */
                enum status_t
                {
                    WAITING = 0,          // 等待条件触发
                    SENT = 1,             // 已发往 Ts，未收到回报
                    WORKING = 2,          // 柜台已接受 / 部分成交，仍在途
                    FILLED = 3,           // 全部成交
                    PARTIAL_DONE = 4,     // 部分成交后剩余撤销（IOC 常见）
                    CANCELED = 5,         // 未成交即撤销（IOC 无对手）
                    REJECTED = 6,         // 被 Ts 风控或柜台拒绝
                    FAILED = 7            // 无法创建或无法下单（参数错误、未经 Ts）
                };

                /* 创建失败（参数非法、交易对象不是 Ts）时返回空指针。 */
                static std::shared_ptr<cond_trader_t> new_cond_trader(
                    std::shared_ptr<ploutus::i::sender_i> monitor,
                    std::shared_ptr<ploutus::i::sender_i> trader,
                    const std::string& instr, const boost::filesystem::path& trade_file, const bool to_buy);

                static std::shared_ptr<cond_trader_t> new_cond_trader(
                    std::shared_ptr<ploutus::i::sender_i> monitor,
                    std::shared_ptr<ploutus::i::sender_i> trader,
                    const std::string& instr,
                    const std::string& price_cond,
                    const uint64_t& volume,
                    const std::string& trade_price,
                    const std::string& mode);

                ~cond_trader_t(void);
                cond_trader_t(const cond_trader_t&) = delete;
                cond_trader_t& operator = (const cond_trader_t&) = delete;
                virtual void recv(const protobuf::msg_t& msg) override final;

                status_t status() const;
                int64_t filled_volume() const;
                static const char* status_name(status_t status);

            private:
                cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string& instr, const boost::filesystem::path& trade_file, const bool to_buy);
                cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string& instr, const std::string& price_cond, const uint64_t& volume, const std::string& trade_price, const std::string& mode);

            private:
                void do_trade();
                void do_deduce_upper_low();
                void do_parse_mode(const std::string& mode);
                bool do_check_price_cond(const double& price);
                void do_parse_price_cond(const std::string& price_cond);
                bool do_parse_trade_price(const std::string& trade_price);
                bool do_resolve_limit_price(const protobuf::market_data_t& md);
                void do_on_order_result(const protobuf::order_result_t& result);
                void set_status(status_t status);
                static bool routes_through_trade_server(const std::shared_ptr<ploutus::i::sender_i>& trader);
                static void do_init(std::shared_ptr<ploutus::i::sender_i> monitor, std::shared_ptr<cond_trader_t>& pricer, const std::string& instr);

            private:
                uint64_t volume_ = 0;
                std::atomic<bool> done_;                    // 已触发（或无需再触发）
                double price_ = 0.0;                        // 触发价
                double trade_price_ = 0.0;                  // 委托价（LIMIT_BIT 时于触发时刻确定）
                std::string instr_;
                protobuf::place_order_t order_;
                std::shared_ptr<ploutus::i::sender_i> trader_;
                bool direction_set_ = false;                // mode 中显式指定了开平
                protobuf::place_order_t::direction_t direction_ = protobuf::place_order_t::OPEN;

                mutable std::mutex state_mutex_;            // 行情线程与 Ts 回报线程共用
                status_t status_ = WAITING;
                int64_t filled_volume_ = 0;

            private:
                enum
                {
                    BUY_BIT = 1,
                    IMMEDIATE_BIT = 2,
                    LESS_BIT = 4,
                    EQUAL_BIT = 8,
                    LIMIT_BIT = 16,
                    UPPER_BIT = 32
                };
                std::atomic<uint16_t> flags_;
        };
    }
}
#endif
