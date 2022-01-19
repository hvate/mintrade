/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved.
 */
#include "test_place_order_t.h"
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
using ploutus::i::sender_i;
using ploutus::log::logger_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::market_data_t;
using ploutus::signal::signal_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::strategy_parser_t;

static const char * const _LOG = "[place_order_test]";

test_place_order_t::test_place_order_t(
    shared_ptr<sender_i> trade_server,
    shared_ptr<sender_i> signal_server):
    trade_server_(trade_server),
    signal_server_(signal_server)
{
}

shared_ptr<test_place_order_t> test_place_order_t::new_test_place_order(
    shared_ptr<sender_i> trade_server,
    shared_ptr<sender_i> signal_server)
{
    auto test_place_order = shared_ptr<test_place_order_t> (
        new test_place_order_t(trade_server, signal_server));
    return test_place_order;
}

test_place_order_t::~test_place_order_t()
{
}

void test_place_order_t::init(const string & strategy_name)
{
    logger_t::info("{} Initializing strategy {}",
                   _LOG, strategy_name);
    string symbol = strategy_parser_t::get_string_param(strategy_name, "trade_symbol");
    max_price_ = symbol_parser_t::get_max_price(symbol);
    min_price_ = symbol_parser_t::get_min_price(symbol);
    contract_ = symbol_parser_t::get_contract(symbol);
    count_ = 100;
    
    logger_t::verbose("{} contract {} max {} min {}",
                      _LOG, contract_, max_price_, min_price_);
    subscribe_symbol(symbol);
}

void test_place_order_t::subscribe_symbol(
    const string & symbol)
{
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    signal_server_.lock()->send(mkt_msg, shared_from_this());
}

void test_place_order_t::recv(const msg_t & msg)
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
        auto time_strategy = calendar_time_t::local_time();
        logger_t::verbose(
                "{} "
                "[marketdata]"
                "timestamp_exchange: {} "
                "timestamp_strategy: {} "
                "lastprice: {} "
                "volume: {} "
                "bidprice1: {} "
                "bidvolume1: {} "
                "askprice1: {} "
                "askvolume1: {}",
                _LOG,
                string(time_exchange),
                string(time_strategy),
                md.lastprice(),
                md.volume(),
                md.bid(0).price(),
                md.bid(0).volume(),
                md.ask(0).price(),
                md.ask(0).volume());

        count_ += 1;
        if (count_%10==0)
        {
            logger_t::verbose("{} order count_ {}", _LOG, count_);
            place_order(1, min_price_);
        }
        return;
    }
    else if (msg.type==msg_t::ORD_STS)
    {
        const order_result_t order_result = *static_cast<const order_result_t *>(msg.buf);
        order_update(order_result);
        return;
    }
    else
    {
        logger_t::erro("{} unexpected msg type", _LOG);
        return;
    }
}

void test_place_order_t::place_order(int volume, double price)
{
    auto new_order = shared_ptr<place_order_t> (new place_order_t);
    new_order->set_timestamp(calendar_time_t::local_time().nano_since_epoch());
    new_order->set_contract(contract_);
    new_order->set_price(price);
    new_order->set_volume(volume);
    new_order->set_time_condition(place_order_t::IOC);
    msg_t msg = {msg_t::PLC_ORD, &(*new_order)};

    logger_t::verbose(
            "{} [place_order] "
            "contract {} "
            "side {} "
            "targetPrice {} "
            "tragetQty {}",
            _LOG,
            contract_, 
            (volume > 0 ? "BUY":"SELL"),
            lexical_cast<string>(price),
            lexical_cast<string>(volume));
    trade_server_->send(msg, shared_from_this());
}


void test_place_order_t::order_update(const order_result_t order_result)
{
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
