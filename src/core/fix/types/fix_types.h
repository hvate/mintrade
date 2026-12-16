/*
 * 2026 Hvate
 * All rights reserved.
 *
 * fix_types — FIX 字段的基本类型：MsgType、买卖方向、委托类型、执行类型、委托状态、开平、行情条目类型、
 * 订阅请求类型等枚举，以及 string_t / price_t / qty_t 值类型。
 */
#ifndef __PLOUTUS_FIX_TYPES_FIX_TYPES__
#define __PLOUTUS_FIX_TYPES_FIX_TYPES__

#include <string>

namespace ploutus
{
    namespace fix
    {
        namespace types
        {
            enum class msg_type_t
            {
                NEW_ORDER_SINGLE,
                EXECUTION_REPORT,
                MARKET_DATA_REQUEST,
                MARKET_DATA_SNAPSHOT_FULL_REFRESH,
            };

            enum class side_t
            {
                BUY,
                SELL,
            };

            enum class ord_type_t
            {
                MARKET,
                LIMIT,
            };

            enum class exec_type_t
            {
                NEW,
                TRADE,
                REJECTED,
            };

            enum class ord_status_t
            {
                NEW,
                FILLED,
                REJECTED,
            };

            enum class position_effect_t
            {
                OPEN,
                CLOSE,
                CLOSE_TODAY,
            };

            enum class md_entry_type_t
            {
                BID,
                OFFER,
                TRADE,
                OPEN_INTEREST,
                SETTLEMENT_PRICE,
                TRADE_VOLUME,
            };

            enum class subscription_request_type_t
            {
                SUBSCRIBE,
                UNSUBSCRIBE,
            };

            class string_t
            {
                public:
                    string_t() = default;
                    explicit string_t(const std::string& value) : value_(value) {}
                    string_t& operator=(const std::string& value)
                    {
                        value_ = value;
                        return *this;
                    }

                    const std::string& value() const { return value_; }

                private:
                    std::string value_;
            };

            class price_t
            {
                public:
                    explicit price_t(double value) : value_(value) {}
                    double value() const { return value_; }
                    operator double() const { return value_; }

                private:
                    double value_;
            };

            class qty_t
            {
                public:
                    explicit qty_t(double value) : value_(value) {}
                    double value() const { return value_; }

                private:
                    double value_;
            };
        }
    }
}

#endif
