/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_journal_t.h — Ts 订单流水文件：只追加，一行一个事件，重启后读回以接管旧单。
 *
 * 行格式（与日志一致，key=value，值内不含空格）：
 *   place  ts_id=12 owner=rb_strat contract=rb1705 price=3500 volume=-5 direction=0 tc=1 td_id=1003 session=20261209/1/12345
 *   bind   ts_id=12 td_id=1003 session=20261209/1/12345
 *   report ts_id=12 status=3 filled=-2 cancel=0 remain=-3 avg_px=3500 exch_id=123 done=0
 *   cancel ts_id=12
 *
 * 写入时机：place 在发往柜台之前写（先写后发），cancel 在撤单发往柜台之前写，bind / report 在 Ts 收到回报时写。
 * Td 能发单前预取柜台单号（order_ref_source_i，如 CTP）时，place 行就带 td_id 和 session，不再写 bind；
 * 不能预取的柜台没有这两项，等 NEW 回报带来单号再写 bind。读回时两种写法都认。
 * 每行都 fflush；place、bind 和终态 report 另外 fdatasync，进程崩溃或整机掉电都不丢。
 * 中间 report（未完结）只 fflush：掉电可能丢，但它是累计量，会被后续回报覆盖；恢复时仍以柜台查询为准。
 * cancel 只 fflush：它只用来在重启后恢复按合约的撤单计数（account_guard_t），掉电少记几笔不影响订单接管。
 */
#ifndef __PLOUTUS_OMS_ORDER_JOURNAL_T__
#define __PLOUTUS_OMS_ORDER_JOURNAL_T__

#include "protobuf/order_t.pb.h"

#include <map>
#include <cmath>
#include <cstdio>
#include <string>
#include <cstdint>

namespace ploutus
{
    namespace trade
    {
        using ploutus::protobuf::place_order_t;
        using ploutus::protobuf::order_result_t;

        /* 一笔订单在流水中的最后已知状态 */
        struct journal_order_t
        {
            uint64_t ts_id = 0;
            std::string owner;                // 策略名；无名策略为空
            std::string contract;
            double  price = 0.0;
            int64_t volume = 0;               // 带符号：买正卖负
            place_order_t::direction_t direction = place_order_t::OPEN;
            place_order_t::time_condition_t time_condition = place_order_t::GFD;
            uint64_t td_id = 0;               // 柜台单号（OrderRef 数值），未绑定为 0
            std::string session;              // 交易日/FrontID/SessionID
            std::string exch_id;              // 交易所委托编号
            int64_t filled = 0;
            int64_t cancel = 0;
            int64_t remain = 0;
            int64_t cancel_requests = 0;      // Ts 为这笔单发往柜台的撤单笔数
            double  avg_px = NAN;
            int     status = 0;
            bool    done = false;
            bool    has_place = false;        // 读到了 place 行（只有 bind / report 的残缺记录不可接管）
        };

        class order_journal_t final
        {
            public:
                order_journal_t() = default;
                ~order_journal_t();

                order_journal_t(const order_journal_t&) = delete;
                order_journal_t& operator = (const order_journal_t&) = delete;

                /* 读回已有内容并以追加方式打开；失败返回 false */
                bool open(const std::string& path);
                bool is_open() const { return file_ != nullptr; }
                const std::string& path() const { return path_; }

                /* 打开时读回的订单（按 Ts 单号） */
                const std::map<uint64_t, journal_order_t>& orders() const { return orders_; }
                uint64_t max_ts_id() const { return max_ts_id_; }

                /* 记下单；td_id 非 0 时连同发单前预取的柜台单号和会话一起记，省掉之后的 bind 行。落盘 */
                void record_place(uint64_t ts_id, const std::string& owner, const place_order_t& order, uint64_t td_id = 0,
                    const std::string& session = std::string());
                void record_bind(uint64_t ts_id, uint64_t td_id, const std::string& session);
                void record_report(uint64_t ts_id, const order_result_t& result);
                void record_cancel(uint64_t ts_id);

                /* 解析一行；不认识的行返回 false（供单测使用） */
                static bool apply_line(const std::string& line, std::map<uint64_t, journal_order_t>& orders);

                /* 去掉首尾空白，内部空白和 '=' 换成 '_'；流水里的字符串值都经过它（如 CTP 的 OrderSysID 带前导空格） */
                static std::string clean(const std::string& value);

            private:
                void write_line(const std::string& line, bool durable = false);

                std::string path_;
                uint64_t max_ts_id_ = 0;
                std::FILE* file_ = nullptr;
                std::map<uint64_t, journal_order_t> orders_;
        };
    } // namespace trade
} // namespace ploutus

#endif
