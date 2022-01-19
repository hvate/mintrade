/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved.
 */
#include "delay_test_t.h"
#include "market_stat_t.h"

#include "protobuf/subscription_t.pb.h"
#include "../../time/calendar_time_t.h"
#include "../../log/logger_t.h"
#include "../../utils/symbol_parser_t.h"
#include "../../utils/signal_parser_t.h"
#include "../../utils/strategy_parser_t.h"
#include "../../signal/signal_t.h"
#include "../../protobuf/utils.h"
#include <boost/lexical_cast.hpp>

using namespace ploutus::pricer::strategy;

using boost::lexical_cast;

using std::string;
using std::shared_ptr;
using std::pair;
using std::map;
using std::abs;
using std::isnan;
using std::sqrt;
using ploutus::i::sender_i;
using ploutus::log::logger_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::market_data_t;
using ploutus::signal::signal_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::strategy_parser_t;

static const char * const _LOG = "[delay_test_t]";

delay_test_t::delay_test_t(
    shared_ptr<sender_i> trade_server,
    shared_ptr<sender_i> signal_server,
    string symbol,
    int delay,
    int interval,
    int total_ticks,
    int up_down_tick):
    trade_server_(trade_server),
    signal_server_(signal_server),
    delay_(delay),
    interval_(interval),
    total_ticks_(total_ticks),
    up_down_tick_(up_down_tick),
    contract_(symbol_parser_t::get_contract(symbol)),
    ticksize_(symbol_parser_t::get_ticksize(symbol)),
    count_(0)
{
    if (abs(up_down_tick_) < 10)
    {
        up_down_tick_ = (up_down_tick>0 ? 10 : -10);
        logger_t::warn("{} reset up_down_tick {}",
                       _LOG, up_down_tick_);
    }
    
    logger_t::info("{} Initialized contract {} ticksize {} "
                   "interval {} total {} up_down_tick {} count {}",
                   _LOG, contract_, ticksize_,
                   interval_, total_ticks_, up_down_tick_, count_);
}

shared_ptr<delay_test_t> delay_test_t::new_delay_tester(
    shared_ptr<sender_i> trade_server,
    shared_ptr<sender_i> signal_server,
    string symbol,
    int delay,
    int interval,
    int total_ticks,
    int up_down_tick)
{
    auto tester = shared_ptr<delay_test_t> (
        new delay_test_t(trade_server,
                         signal_server,
                         symbol,
                         delay,
                         interval,
                         total_ticks,
                         up_down_tick));
    return tester;
}

delay_test_t::~delay_test_t()
{
}


void delay_test_t::subscribe_symbol(
    const string & symbol)
{
    subscription_t sub_mkt;
    logger_t::console("{} subscribe symbol {}",
                      _LOG, symbol);
    sub_mkt.set_name(symbol);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    signal_server_.lock()->send(mkt_msg, shared_from_this());
}

void delay_test_t::unsubscribe_symbol()
{
    unsubscription_t uns;
    logger_t::console("{} unsubscribe symbol", _LOG);
    msg_t msg = {msg_t::UNS_SYM, &uns};
    signal_server_.lock()->send(msg, shared_from_this());
}

void delay_test_t::stop_test()
{
    unsubscribe_symbol();
    logger_t::console("=======================================");
    logger_t::console("{} start calculating stats", _LOG);

    if (place_order_times_.size()!=order_response_times_.size())
    {
        logger_t::erro("{} place order/order response mismatch!", _LOG);
        return;
    }

    int num_orders = int(order_response_times_.size());
    
    double total = 0;
    double total_sq = 0;
    double max_delay = 0;
    double min_delay = 999999999;
    double current_delay;
    for (int i=0; i< num_orders; i++)
    {
        current_delay = double(order_response_times_[i] - place_order_times_[i]);
        max_delay = double(max_delay>current_delay ? max_delay:current_delay);
        min_delay = double(min_delay<current_delay ? min_delay:current_delay);
        total += current_delay;
        total_sq += current_delay*current_delay;
        logger_t::verbose("i {} 1 {} 2 {} cur {} max {} min {} total {}",
                          i, order_response_times_[i], place_order_times_[i],
                          current_delay, max_delay, min_delay, total);
    }
    double std = sqrt(total_sq/(num_orders-1));
    logger_t::console("{} order has been placed", place_order_times_.size());
    logger_t::console("avg {}us std {}us max {}us min {}us",
                      total/(1000*place_order_times_.size()),
                      std/1000,
                      max_delay/1000,
                      min_delay/1000);
    return;
}

void delay_test_t::recv(const msg_t & msg)
{
    if (msg.type==msg_t::ACK_MKT)
    {
        const subscription_result_t ack_mkt
            = *static_cast<const subscription_result_t *>(msg.buf);
        if (ack_mkt.is_accept())
        {
            logger_t::info("{} subscribe market data {} successfully",
                           _LOG, ack_mkt.name());
        }
        else
        {
            logger_t::erro("{} cannot subscribe market data {}",
                           _LOG, ack_mkt.name());
        }
        return;
    }
    else if (msg.type==msg_t::PUB_MKT)
    {
        const market_data_t md = *static_cast<const market_data_t *>(msg.buf);
        auto time_exchange = calendar_time_t::from_nano_since_epoch(md.timestamps().exchange());

        double target_price = md.lastprice() + up_down_tick_*ticksize_;
        logger_t::verbose(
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
                string(time_exchange),
                md.lastprice(),
                md.volume(),
                md.bid(0).price(),
                md.bid(0).volume(),
                md.ask(0).price(),
                md.ask(0).volume(),
                md.has_max_price() ? md.max_price():0.0,
                md.has_min_price() ? md.min_price():0.0,
                target_price,
                up_down_tick_>0 ? "SELL" : "BUY");
        if (delay_ > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay_));
            logger_t::verbose("{} after delay {}ms", _LOG, delay_);
        }
        count_ += 1;
        if (count_%interval_==0 && total_ticks_>0)
        {
            logger_t::verbose("{} count_ {}", _LOG, count_);
            place_order(target_price);
            total_ticks_--;
            return;
        }
        if (total_ticks_==0)
        {
            stop_test();
        }
    }
    else if (msg.type==msg_t::ORD_STS)
    {
        const order_result_t order_result = *static_cast<const order_result_t *>(msg.buf);
        order_update(order_result);
        return;
    }
    else if (msg.type==msg_t::AKU_MKT)
    {
    }
    else
    {
        logger_t::erro("{} unexpected msg type", _LOG);
        return;
    }
}

void delay_test_t::place_order(double price)
{
    int volume = (up_down_tick_>0 ? -1:1);
    auto new_order = shared_ptr<place_order_t> (new place_order_t);
    uint64_t now = calendar_time_t::local_time().nano_since_epoch();
    new_order->set_timestamp(now);
    new_order->set_contract(contract_);
    new_order->set_price(price);
    new_order->set_volume(volume);
    new_order->set_time_condition(place_order_t::IOC);
    msg_t msg = {msg_t::PLC_ORD, &(*new_order)};

    place_order_times_.push_back(now);
    logger_t::verbose("{} update place_order_times {}", _LOG, now);
    
    logger_t::verbose(
            "{} [place_order] "
            "contract {} "
            "side {} "
            "targetPrice {} "
            "tragetQty {}",
            _LOG,
            contract_,
            volume > 0 ? "BUY":"SELL",
            lexical_cast<string>(price),
            lexical_cast<string>(volume));
    trade_server_->send(msg, shared_from_this());
}


void delay_test_t::order_update(const order_result_t order_result)
{
    if (order_result.status()==order_result_t::ACCEPT ||
        order_result.status()==order_result_t::REJECT)
    {
        uint64_t now = calendar_time_t::local_time().nano_since_epoch();
        order_response_times_.push_back(now);
        logger_t::verbose("{} update order_response_times {}", _LOG, now);
        logger_t::console("{} delay {}us",
                          _LOG, double(order_response_times_.back()-place_order_times_.back())/1000);
    }
    
    string type = "type:";
    string symbol = "symbol:" + order_result.contract();
    string side = "";
    if (order_result.has_volume())
    {
        side =  order_result.volume()>0 ? "side:BUY":"side:SELL";
    }
    string filledprice = "";
    if (order_result.has_price())
    {
        filledprice = "filledPrice:" + lexical_cast<string>(order_result.price());
    }
    string targetprice  = "";
    if (order_result.has_price())
    {
        targetprice = "targetPrice:" + lexical_cast<string>(order_result.price());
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
                logger_t::warn("{} UNKNOWN order status {}", _LOG, int(order_result.status()));	  
                return;
        }
        logger_t::verbose("{} [receive order response] {} {} {} {}",
                _LOG,
                type, symbol, side, filledprice);
        return;
    }
    if (order_result.status() == order_result_t::FILLED)
    {
        type += "FILLED";
    }
    else if (order_result.status()==order_result_t::PARTIAL)
    {
        type += "PARTIAL";
    }

    string targetQty = "targetQty:" + lexical_cast<string>(order_result.volume() + order_result.remain_volume());
    string filledQty = "filledQty:" + lexical_cast<string>(order_result.volume())
        + "@" + lexical_cast<string>(order_result.price());
    logger_t::verbose(
            "{} [receive order reponse]: {} {} {} {} {} {}",
            _LOG, 
            type, symbol, side, filledprice, targetQty, filledQty);
}
