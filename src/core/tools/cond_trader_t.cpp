/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cond_trader_t 实现 — 解析触发条件、委托价和模式，按最新价判断是否触发，确定委托价后下单并跟踪回报。
 */

#include "cond_trader_t.h"
#include "ploutus/utils/csv_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/parse_number.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/trade/server/trade_server_t.h"
#include "ploutus/trade/self_trade/self_trader_t.h"

#include <cctype>
#include <cstdlib>

using namespace ploutus::pricer;
using ploutus::utils::csv_t;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::subscription_t;

using boost::filesystem::path;

namespace
{
    const char* k_log_tag = "[cond_trader]";

    // 价格比较容差：只用于吸收浮点误差，与合约最小变动价位无关
    constexpr double k_price_epsilon = 1e-9;
}

void cond_trader_t::do_parse_mode(const std::string& mode)
{
    if (mode.empty()) return;

    switch (std::toupper(static_cast<unsigned char>(mode[0])))
    {
        case 'B':
            flags_ |= BUY_BIT;
            break;

        case 'S':
            flags_ &= ~BUY_BIT;
            break;

        default:
            PLOUTUS_LOGW("{} unknown side '{}' in mode '{}', expect B or S", k_log_tag, mode[0], mode);
            return;
    }

    for (std::size_t i = 1; i < mode.size(); ++i)
    {
        switch (std::toupper(static_cast<unsigned char>(mode[i])))
        {
            case 'I':
                flags_ |= IMMEDIATE_BIT;
                break;

            case 'O':
                direction_ = place_order_t::OPEN;
                direction_set_ = true;
                break;

            case 'C':
                direction_ = place_order_t::CLOSE;
                direction_set_ = true;
                break;

            case 'T':
                direction_ = place_order_t::CLOSE_TODAY;
                direction_set_ = true;
                break;

            case 'Y':
                direction_ = place_order_t::CLOSE_YESTERDAY;
                direction_set_ = true;
                break;

            default:
                PLOUTUS_LOGW("{} ignore unknown flag '{}' in mode '{}'", k_log_tag, mode[i], mode);
                break;
        }
    }
}

bool cond_trader_t::do_parse_trade_price(const std::string& trade_price)
{
    if (trade_price.empty())
    {
        PLOUTUS_LOGW("{} empty trade_price string", k_log_tag);
        return false;
    }

    flags_ |= LIMIT_BIT;
    switch (std::toupper(static_cast<unsigned char>(trade_price[0])))
    {
        case 'U':
            flags_ |= UPPER_BIT;
            return true;
        case 'L':
            flags_ &= ~UPPER_BIT;
            return true;
        case 'S':
            return false;
        default:
            flags_ &= ~LIMIT_BIT;
            trade_price_ = ploutus::utils::parse_double(trade_price, "cond_trader " + instr_ + " trade_price");
            return true;
    }
}

void cond_trader_t::do_parse_price_cond(const std::string& price_cond)
{
    price_ = trade_price_ = 0.0;
    auto price_pos = price_cond.find_first_not_of(">=<");
    if (price_pos == std::string::npos) return;

    price_ = trade_price_ = ploutus::utils::parse_double(price_cond.substr(price_pos), "cond_trader " + instr_ + " price_cond");
    switch (price_cond[0])
    {
        case '>':
            flags_ &= ~LESS_BIT;
            break;
        case '<':
            flags_ |= LESS_BIT;
            break;
        default:
            return;
    }

    if (price_cond.size() < 2) return;

    if (price_cond[1] == '=') flags_ |= EQUAL_BIT;
}

bool cond_trader_t::do_check_price_cond(const double& price)
{
    if (flags_ & LESS_BIT) return price < price_ - k_price_epsilon || ((flags_ & EQUAL_BIT) && price <= price_ + k_price_epsilon);
    return price > price_ + k_price_epsilon || ((flags_ & EQUAL_BIT) && price >= price_ - k_price_epsilon);
}

void cond_trader_t::do_deduce_upper_low()
{
    if (flags_ & BUY_BIT)
    {
        flags_ |= UPPER_BIT;
    }
    else
    {
        flags_ &= ~UPPER_BIT;
    }
}

// 激进委托价：涨停（UPPER）/ 跌停价；行情未带涨跌停时退而用对手一档价。
// 都拿不到时返回 false，本笔行情不触发，等待下一笔。
bool cond_trader_t::do_resolve_limit_price(const market_data_t& md)
{
    const bool upper = flags_ & UPPER_BIT;
    double price = upper ? md.max_price() : md.min_price();
    if (price <= 0.0)
    {
        if (upper && md.ask_size() > 0)
        {
            price = md.ask(0).price();
        }
        else if (!upper && md.bid_size() > 0)
        {
            price = md.bid(0).price();
        }
    }

    if (!(price > 0.0))
    {
        PLOUTUS_LOGW("{} {} no {} price in market data, wait for next tick", k_log_tag, instr_, upper ? "limit-up/ask" : "limit-down/bid");
        return false;
    }

    trade_price_ = price;
    return true;
}

cond_trader_t::cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string& instr, const path& trade_file, const bool to_buy)
  : done_(true), instr_(instr), trader_(trader), flags_(to_buy ? BUY_BIT | LESS_BIT : 0)
{
    csv_t csv(trade_file);
    while (const auto row = csv.next_row())
    {
        if (row.col_num() < 3 || row.as_string(0) != instr) continue;

        done_.store(false);
        do_parse_price_cond(row.as_string(1));
        volume_ = row.as_uint(2);
        if (row.col_num() < 4) return;

        if (row.col_num() >= 5) do_parse_mode(row.as_string(4));

        if (!do_parse_trade_price(row.as_string(3))) do_deduce_upper_low();
    }
}

cond_trader_t::cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string& instr, const std::string& price_cond, const uint64_t& volume, const std::string& trade_price, const std::string& mode)
  : volume_(volume), done_(false), instr_(instr), trader_(trader), flags_(0)
{
    do_parse_price_cond(price_cond);
    // 先解析买卖方向：trade_price 为 "S" 时要按方向推出涨停 / 跌停
    do_parse_mode(mode);

    if (!trade_price.empty() && !do_parse_trade_price(trade_price)) do_deduce_upper_low();
}

void cond_trader_t::do_trade()
{
    bool expected = false;
    if (!done_.compare_exchange_strong(expected, true)) return;

    const bool buy = flags_ & BUY_BIT;
    const auto direction = direction_set_ ? direction_ : (buy ? place_order_t::OPEN : place_order_t::CLOSE_TODAY);
    order_.set_price(trade_price_);
    order_.set_volume(buy ? static_cast<int64_t>(volume_) : -static_cast<int64_t>(volume_));
    order_.set_timestamp(calendar_time_t::local_time().nano_since_epoch());
    order_.set_direction(direction);

    PLOUTUS_LOGI("{} {} triggered={} {}@{} direction {}", k_log_tag, instr_, buy ? "BUY" : "SELL", volume_, trade_price_, static_cast<int>(direction));
    set_status(SENT);
    msg_t msg = { msg_t::PLC_ORD, &order_ };
    trader_->send(msg, shared_from_this());
}

void cond_trader_t::set_status(const status_t status)
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    status_ = status;
}

cond_trader_t::status_t cond_trader_t::status() const
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    return status_;
}

int64_t cond_trader_t::filled_volume() const
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    return filled_volume_;
}

const char* cond_trader_t::status_name(const status_t status)
{
    switch (status)
    {
        case WAITING:      return "WAITING";
        case SENT:         return "SENT";
        case WORKING:      return "WORKING";
        case FILLED:       return "FILLED";
        case PARTIAL_DONE: return "PARTIAL_DONE";
        case CANCELED:     return "CANCELED";
        case REJECTED:     return "REJECTED";
        case FAILED:       return "FAILED";
    }
    return "UNKNOWN";
}

void cond_trader_t::do_on_order_result(const order_result_t& result)
{
    status_t next = WORKING;
    const int64_t filled = std::llabs(result.filled_volume());
    switch (result.status())
    {
        case order_result_t::REJECT:
            next = REJECTED;
            break;
        case order_result_t::FILLED:
            next = FILLED;
            break;
        case order_result_t::CANCEL_REJECTED:
            return;
        default:
            if (result.done()) next = filled == 0 ? CANCELED : (filled >= static_cast<int64_t>(volume_) ? FILLED : PARTIAL_DONE);
            break;
    }

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        status_ = next;
        filled_volume_ = filled;
    }

    if (next == REJECTED)
    {
        PLOUTUS_LOGE("{} {} order rejected, reason {}", k_log_tag, instr_, static_cast<int>(result.reason()));
    }
    else if (result.done())
    {
        PLOUTUS_LOGI("{} {} order done={} filled {}/{}", k_log_tag, instr_, status_name(next), filled, volume_);
    }
}

bool cond_trader_t::routes_through_trade_server(const std::shared_ptr<ploutus::i::sender_i>& trader)
{
    return std::dynamic_pointer_cast<ploutus::trade::trade_server_t>(trader)
        || std::dynamic_pointer_cast<ploutus::trade::self_trader_t>(trader);
}

static inline void _subscribe_pricer(std::shared_ptr<ploutus::i::sender_i> monitor, const std::string& instr, std::shared_ptr<cond_trader_t> pricer)
{
    subscription_t subscription;
    subscription.set_name(instr);
    msg_t msg = { msg_t::SUB_MKT, &subscription };
    monitor->send(msg, pricer);
}

void cond_trader_t::do_init(std::shared_ptr<ploutus::i::sender_i> monitor, std::shared_ptr<cond_trader_t>& pricer, const std::string& instr)
{
    pricer->order_.set_contract(instr);
    pricer->order_.set_time_condition(place_order_t::IOC);
    if (pricer->done_.load())
    {
        pricer.reset();
        return;
    }

    if (!routes_through_trade_server(pricer->trader_))
    {
        // 直连 Td 会绕过 Ts 风控（价格、仓位、保证金、自成交）
        PLOUTUS_LOGE("{} {} trader must be a trade server (Ts), refuse to create", k_log_tag, instr);
        pricer.reset();
        return;
    }

    if (pricer->volume_ == 0)
    {
        PLOUTUS_LOGE("{} {} volume must be positive, refuse to create", k_log_tag, instr);
        pricer.reset();
        return;
    }

    // 立即单且委托价为固定价时直接下单；需要涨跌停 / 对手价的立即单等第一笔行情
    if ((pricer->flags_ & IMMEDIATE_BIT) && !(pricer->flags_ & LIMIT_BIT))
    {
        pricer->do_trade();
        return;
    }

    _subscribe_pricer(monitor, instr, pricer);
}

std::shared_ptr<cond_trader_t> cond_trader_t::new_cond_trader(
    std::shared_ptr<ploutus::i::sender_i> monitor,
    std::shared_ptr<ploutus::i::sender_i> trader,
    const std::string& instr,
    const path& trade_file,
    const bool to_buy)
{
    auto pricer = std::shared_ptr<cond_trader_t>(new cond_trader_t(trader, instr, trade_file, to_buy));
    do_init(monitor, pricer, instr);
    return pricer;
}

std::shared_ptr<cond_trader_t> cond_trader_t::new_cond_trader(
    std::shared_ptr<ploutus::i::sender_i> monitor,
    std::shared_ptr<ploutus::i::sender_i> trader,
    const std::string& instr,
    const std::string& price_cond,
    const uint64_t& volume,
    const std::string& trade_price,
    const std::string& mode)
{
    auto pricer = std::shared_ptr<cond_trader_t>(new cond_trader_t(trader, instr, price_cond, volume, trade_price, mode));
    do_init(monitor, pricer, instr);
    return pricer;
}

cond_trader_t::~cond_trader_t()
{
}

void cond_trader_t::recv(const msg_t& msg)
{
    if (msg.type == msg_t::ORD_STS)
    {
        do_on_order_result(*static_cast<const order_result_t*>(msg.buf));
        return;
    }

    if (msg.type != msg_t::PUB_MKT || done_.load()) return;

    const market_data_t& md = *static_cast<const market_data_t*>(msg.buf);
    const bool immediate = flags_ & IMMEDIATE_BIT;
    if (!immediate && !do_check_price_cond(md.lastprice())) return;

    // 激进价在触发时刻按当笔行情确定；取不到价格则不消耗触发，等下一笔
    if ((flags_ & LIMIT_BIT) && !do_resolve_limit_price(md)) return;

    do_trade();
}
