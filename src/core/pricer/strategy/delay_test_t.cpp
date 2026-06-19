/*
 * 2026 Hvate
 * All rights reserved.
 *
 * delay_test_t 实现 — PUB_MKT 驱动发单节奏，ORD_STS ACCEPT/REJECT 记录响应时间并算均值/标准差。
 */

#include "delay_test_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;

using ploutus::i::sender_i;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_result_t;

using ploutus::utils::symbol_parser_t;

static const char * const _LOG = "[delay_test_t]";

/** 解析 ticksize；|up_down_tick|<10 时重置为 ±10 并打 WARN。 */
delay_test_t::delay_test_t(std::shared_ptr<sender_i> trade_server, std::shared_ptr<sender_i> signal_server, std::string symbol, int delay, int interval, int total_ticks, int up_down_tick)
    : count_(0),
      delay_(delay),
      interval_(interval),
      ticksize_(symbol_parser_t::get_ticksize(symbol)),
      total_ticks_(total_ticks),
      up_down_tick_(up_down_tick),
      contract_(symbol_parser_t::get_contract(symbol)),
      signal_server_(signal_server),
      trade_server_(trade_server)
{
    if (std::abs(up_down_tick_) < 10)
    {
        up_down_tick_ = (up_down_tick>0 ? 10 : -10);
        PLOUTUS_LOGW("{} reset up_down_tick {}", _LOG, up_down_tick_);
    }
    
    PLOUTUS_LOGI("{} Initialized contract {} ticksize {} "
                   "interval {} total {} up_down_tick {} count {}",
                   _LOG, contract_, ticksize_,
                   interval_, total_ticks_, up_down_tick_, count_);
}

/** 工厂：shared_ptr 包装私有构造。 */
std::shared_ptr<delay_test_t> delay_test_t::new_delay_tester(std::shared_ptr<sender_i> trade_server, std::shared_ptr<sender_i> signal_server, std::string symbol, int delay, int interval, int total_ticks, int up_down_tick)
{
    auto tester = std::shared_ptr<delay_test_t> (new delay_test_t(trade_server, signal_server, symbol, delay, interval, total_ticks, up_down_tick));
    return tester;
}

delay_test_t::~delay_test_t()
{
}

/** SUB_SYM → signal_server_，receptor 为 shared_from_this()。 */
void delay_test_t::subscribe_symbol(const std::string& symbol)
{
    subscription_t sub_mkt;
    PLOUTUS_LOGC("{} subscribe symbol {}", _LOG, symbol);
    sub_mkt.set_name(symbol);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    signal_server_.lock()->send(mkt_msg, shared_from_this());
}

/** UNS_SYM 退订（contract_ 已在构造时确定）。 */
void delay_test_t::unsubscribe_symbol()
{
    unsubscription_t uns;
    PLOUTUS_LOGC("{} unsubscribe symbol", _LOG);
    msg_t msg = {msg_t::UNS_SYM, &uns};
    signal_server_.lock()->send(msg, shared_from_this());
}

/**
 * 配对 place_order_times_ 与 order_response_times_，输出 avg/std/max/min（微秒）。
 * 两向量长度不一致时 LOGE 并 return。
 */
void delay_test_t::stop_test()
{
    unsubscribe_symbol();
    PLOUTUS_LOGC("=======================================");
    PLOUTUS_LOGC("{} start calculating stats", _LOG);

    if (place_order_times_.size() != order_response_times_.size())
    {
        PLOUTUS_LOGE("{} place order/order response mismatch!", _LOG);
        return;
    }

    int num_orders = int(order_response_times_.size());
    
    double total = 0;
    double total_sq = 0;
    double max_delay = 0;
    double min_delay = 999999999;
    double current_delay;
    for (int i = 0; i < num_orders; i++)
    {
        current_delay = double(order_response_times_[i] - place_order_times_[i]);
        max_delay = double(max_delay>current_delay ? max_delay:current_delay);
        min_delay = double(min_delay<current_delay ? min_delay:current_delay);
        total += current_delay;
        total_sq += current_delay*current_delay;
        PLOUTUS_LOGD("i {} 1 {} 2 {} cur {} max {} min {} total {}", i, order_response_times_[i], place_order_times_[i], current_delay, max_delay, min_delay, total);
    }
    double std = std::sqrt(total_sq / (num_orders-1));
    PLOUTUS_LOGC("{} order has been placed", place_order_times_.size());
    PLOUTUS_LOGC("avg {}us std {}us max {}us min {}us", total / (1000 * place_order_times_.size()), std / 1000, max_delay / 1000, min_delay / 1000);
    return;
}

/** ACK_MKT / PUB_MKT / ORD_STS 三分支；PUB_MKT 内可选 delay_ sleep 与 interval_ 发单节奏。 */
void delay_test_t::recv(const msg_t& msg)
{
    if (msg.type == msg_t::ACK_MKT)
    {
        const subscription_result_t ack_mkt = *static_cast<const subscription_result_t *>(msg.buf);
        if (ack_mkt.is_accept())
        {
            PLOUTUS_LOGI("{} subscribe market data {} successfully", _LOG, ack_mkt.name());
        }
        else
        {
            PLOUTUS_LOGE("{} cannot subscribe market data {}", _LOG, ack_mkt.name());
        }
        return;
    }
    else if (msg.type == msg_t::PUB_MKT)
    {
        const market_data_t md = *static_cast<const market_data_t *>(msg.buf);
        auto time_exchange = calendar_time_t::from_nano_since_epoch(md.timestamps().exchange());
        double target_price = md.lastprice() + up_down_tick_*ticksize_;
        PLOUTUS_LOGD(
                "{} "
                "[marketdata]"
                "timestamp_exchange: {} "
                "lastprice: {} "
                "volume: {} "
                "bidprice1: {} "
                "bidvolume1: {} "
                "askprice1: {} "
                "askvolume1: {} "
                "max_price: {} "
                "min_price: {} "
                "target_price: {}"
                "side: {}",
                _LOG,
                std::string(time_exchange),
                md.lastprice(),
                md.volume(),
                md.bid(0).price(),
                md.bid(0).volume(),
                md.ask(0).price(),
                md.ask(0).volume(),
                md.has_max_price() ? md.max_price():0.0,
                md.has_min_price() ? md.min_price():0.0,
                target_price,
                up_down_tick_ > 0 ? "SELL" : "BUY");
        // 模拟策略在收到行情后的处理延迟（毫秒）
        if (delay_ > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay_));
            PLOUTUS_LOGD("{} after delay {}ms", _LOG, delay_);
        }
        count_ += 1;
        if (count_ % interval_== 0 && total_ticks_> 0)
        {
            PLOUTUS_LOGD("{} count_ {}", _LOG, count_);
            place_order(target_price);
            total_ticks_--;
            return;
        }
        if (total_ticks_ == 0)
        {
            stop_test();
        }
    }
    else if (msg.type == msg_t::ORD_STS)
    {
        const order_result_t order_result = *static_cast<const order_result_t *>(msg.buf);
        order_update(order_result);
        return;
    }
    else if (msg.type == msg_t::AKU_MKT)
    {
    }
    else
    {
        PLOUTUS_LOGE("{} unexpected msg type", _LOG);
        return;
    }
}

/** IOC 限价单：volume 符号由 up_down_tick_ 决定，local 纳秒记入 place_order_times_。 */
void delay_test_t::place_order(double price)
{
    int volume = (up_down_tick_> 0 ? -1 : 1);
    auto new_order = std::shared_ptr<place_order_t> (new place_order_t);
    uint64_t now = calendar_time_t::local_time().nano_since_epoch();
    new_order->set_timestamp(now);
    new_order->set_contract(contract_);
    new_order->set_price(price);
    new_order->set_volume(volume);
    new_order->set_time_condition(place_order_t::IOC);
    msg_t msg = {msg_t::PLC_ORD, &(*new_order)};

    place_order_times_.push_back(now);
    PLOUTUS_LOGD("{} update place_order_times {}", _LOG, now);
    
    PLOUTUS_LOGD(
            "{} [place_order] "
            "contract {} "
            "side {} "
            "targetPrice {} "
            "tragetQty {}",
            _LOG,
            contract_,
            volume > 0 ? "BUY":"SELL",
            std::to_string(price),
            std::to_string(volume));
    trade_server_->send(msg, shared_from_this());
}

/** ACCEPT/REJECT 时 push 本地纳秒到 order_response_times_；其余状态仅 DEBUG 日志。 */
void delay_test_t::order_update(const order_result_t order_result)
{
    if (order_result.status() == order_result_t::ACCEPT || order_result.status() == order_result_t::REJECT)
    {
        uint64_t now = calendar_time_t::local_time().nano_since_epoch();
        order_response_times_.push_back(now);
        PLOUTUS_LOGD("{} update order_response_times {}", _LOG, now);
        PLOUTUS_LOGC("{} delay {}us", _LOG, double(order_response_times_.back()-place_order_times_.back())/1000);
    }
    
    std::string type = "type:";
    std::string symbol = "symbol:" + order_result.contract();
    std::string side = "";
    if (order_result.has_volume())
    {
        side =  order_result.volume()>0 ? "side:BUY":"side:SELL";
    }
    std::string filledprice = "";
    if (order_result.has_price())
    {
        filledprice = "filledPrice:" + std::to_string(order_result.price());
    }
    std::string targetprice  = "";
    if (order_result.has_price())
    {
        targetprice = "targetPrice:" + std::to_string(order_result.price());
    }

    if (!order_result.has_volume())
    {
        switch (order_result.status())
        {
            case order_result_t::CANCEL:
                type += "CANCEL";
                break;

            case order_result_t::REJECT:
                type += "REJECT";
                break;

            case order_result_t::ACCEPT:
                type += "ACCEPT";
                break;

            case order_result_t::NEW:
                type += "NEW";
                break;

            default:
                PLOUTUS_LOGW("{} UNKNOWN order status {}", _LOG, int(order_result.status()));	  
                return;
        }
        PLOUTUS_LOGD("{} [receive order response] {} {} {} {}", _LOG, type, symbol, side, filledprice);
        return;
    }
    if (order_result.status() == order_result_t::FILLED)
    {
        type += "FILLED";
    }
    else if (order_result.status() == order_result_t::PARTIAL)
    {
        type += "PARTIAL";
    }

    std::string targetQty = "targetQty:" + std::to_string(order_result.volume() + order_result.remain_volume());
    std::string filledQty = "filledQty:" + std::to_string(order_result.volume()) + "@" + std::to_string(order_result.price());
    PLOUTUS_LOGD("{} [receive order reponse]: {} {} {} {} {} {}", _LOG, type, symbol, side, filledprice, targetQty, filledQty);
}
