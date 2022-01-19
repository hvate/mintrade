/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author, Ping Xu
 */

#include "order_handler_t.h"
#include "utils.h"
#include "../../log/logger_t.h"
#include "../../protobuf/msg_t.h"
#include "../../time/utils.h"
#include "../../i/sender_i.h"
#include "../../i/receptor_i.h"
#include "../../utils/symbol_parser_t.h"
#include "../../utils/strategy_parser_t.h"
#include "protobuf/subscription_t.pb.h"
#include <boost/lexical_cast.hpp>
#include <algorithm>

using namespace ploutus::pricer::strategy;
using std::shared_ptr;
using std::string;
using std::map;
using std::max;
using std::min;
using std::round;
using std::vector;
using std::pair;
using std::unique_lock;
using std::mutex;
using std::recursive_mutex;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::place_order_t_time_condition_t;
using ploutus::log::logger_t;
using boost::lexical_cast;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::strategy_parser_t;
using ploutus::time::nano_to_string;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;

order_handler_t::order_handler_t(
                        const string & contract,
                        const string & strat_name,
                        double ticksize,
                        shared_ptr<position_monitor_t> position_monitor,
                        shared_ptr<sender_i> trade_server,
                        shared_ptr<sender_i> signal_server):
    contract_(contract),
    strat_name_(strat_name),
    tag_("[order_handler " + strat_name + "]"),
    ticksize_(ticksize),
    trade_server_(trade_server),
    signal_server_(signal_server),
    position_monitor_(position_monitor),
    market_data_(nullptr),
    last_order_time_(0L),
    order_number_(0L),
    cancel_count_(0L),
    only_chain_traded_(true)
{
    logger_t::info("{} [order_handler] find ticksize: {}->{}",
                   tag_, contract, ticksize);
}

order_handler_t::order_handler_t(
        const string & strategy_name,
        shared_ptr<sender_i> trade_server,
        shared_ptr<sender_i> signal_server):
    order_handler_t(
            symbol_parser_t::get_contract(
                strategy_parser_t::get_string_param(strategy_name, "trade_symbol")),        
            strategy_name,
            symbol_parser_t::get_ticksize(
                strategy_parser_t::get_string_param(strategy_name, "trade_symbol")),
            shared_ptr<position_monitor_t>(
                new position_monitor_t(
                    symbol_parser_t::get_contract(
                        strategy_parser_t::get_string_param(strategy_name, "trade_symbol")))),
            trade_server,
            signal_server)
{
}

order_handler_t::~order_handler_t()
{
}

void order_handler_t::subscribe()
{
    string symbol = symbol_parser_t::get_symbol(contract_);
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    signal_server_.lock()->send(mkt_msg, shared_from_this());
}

void order_handler_t::subscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor)
{
    string symbol = symbol_parser_t::get_symbol(contract_);
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = {msg_t::SUB_SYM, &sub_mkt};
    signal_server_.lock()->send(mkt_msg, receptor);
}

void order_handler_t::unsubscribe()
{
    unsubscription_t uns;
    msg_t msg = {msg_t::UNS_SYM, &uns};
    signal_server_.lock()->send(msg, shared_from_this());
}

void order_handler_t::unsubscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = {msg_t::UNS_SYM, &uns};
    signal_server_.lock()->send(msg, receptor);
}

void order_handler_t::set_chain(
        shared_ptr<receptor_i> receptor,
        bool only_chain_traded)
{
    only_chain_traded_ = only_chain_traded;
    receptor_wchain_i::set_chain(receptor);
}

static string _status_name(const order_result_t & result, const string & tag)
{
    switch (result.status())
    {
        case order_result_t::CANCEL:
            return "CANCEL";
        case order_result_t::REJECT:
            return "REJECT";
        case order_result_t::FILLED:
            return "FILLED";
        case order_result_t::PARTIAL:
            return "PARTIAL";
        default:
            logger_t::erro("{} [UNEXPECTED status] {} done",
                    tag, int(result.status()));
            return "UNKNOWN";
    }
}

void order_handler_t::recv(const msg_t & msg)
{
    if (msg.type == msg_t::ACK_MKT)
    {
        market_data_ = static_cast<ploutus::signal::market_data_t *>(msg.buf);
        logger_t::info("{} ACK_MKT {}",
                       tag_, market_data_->contract);
        return;
    }
    else if (msg.type==msg_t::AKU_MKT)
    {
        logger_t::info("{} [unsubscribe market data]", tag_);
        return;
    }
    else if (msg.type==msg_t::PUB_MKT)
    {
        assert(market_data_);
        position_monitor_->on_price_updated(get_mid_px(market_data_));
        position_monitor_->log(tag_+" [update_trading_status]: ");
        return;
    }
    assert(market_data_);
    assert(msg.type == msg_t::ORD_STS);

    uint64_t timestamp = market_data_->timestamps.exchange;
    auto result = *static_cast<const order_result_t *>(msg.buf);
    string last_md_time = nano_to_string(timestamp);
    int target_volume = result.remain_volume() + result.filled_volume() + result.cancel_volume();
    string side = target_volume > 0 ? "BUY" : "SELL";
    if (result.status() == order_result_t::NEW)
    {
        if (result.done())
        {
            logger_t::warn("{} [order is rejected in NEW]: orderNum: {} "
                    "reason: {}, px: {}, qty: {} md time: {}",
                    tag_, order_number_,
                    result.reason(),
                    result.target_px(),
                    result.target_vo(),
                    last_md_time);
            position_monitor_->on_order_rejected(result.remain_volume());
        }
        if (!only_chain_traded_)
        {
            chain_recv(msg);
        }
        return;
    }
    else if (result.status() == order_result_t::ACCEPT)
    {
        logger_t::info("{} [receive order response]: orderNum: {} type: {} "
                "symbol: {} side: {} target_px: {} targetQty: {} {} {} {} md_timestamp: {}",
                tag_, order_number_, "ACCEPT",
                result.contract(),
                side,
                result.target_px(),
                target_volume,
                result.remain_volume(),
                result.filled_volume(),
                result.cancel_volume(),
                last_md_time);
        add_order(result);
        if (!only_chain_traded_)
        {
            chain_recv(msg);
        }
        return;
    }
    logger_t::info(
            "{} [receive order response]: orderNum: {} local_id: {} type: {} "
            "symbol: {} side: {} targetPrice: {} filledPrice: {} targetQty: {} filledQty: {}@{} cancelQty: {} remainQty: {} md_timestamp: {}",
            tag_,
            order_number_,
            result.local_id(),
            _status_name(result, tag_),
            result.contract(),
            side,
            result.target_px(),
            result.avg_filled_px(),
            target_volume,
            result.filled_volume(),
            result.avg_filled_px(),
            result.cancel_volume(),
            result.remain_volume(),
            last_md_time);

    if (result.done())
    {
        order_number_++;
        remove_order(result.local_id());
    }
    if (result.time_condition() == place_order_t::IOC)
    {
        position_monitor_->on_trade_done(
                result.filled_volume(),
                result.cancel_volume(),
                result.avg_filled_px());
    }
    else if (result.time_condition() == place_order_t::GFD)
    {
        position_monitor_->on_trade_done(
                result.volume(),
                result.cancel(),
                result.avg_filled_px());
    }
    else
    {
        assert(false);
    }
    position_monitor_->on_price_updated(get_mid_px(market_data_));
    chain_recv(msg);
}

void order_handler_t::add_order(order_result_t result)
{
    auto target_volume = result.remain_volume()
        + result.filled_volume()
        + result.cancel_volume();

    order_info_t order_info =
    {
        result.local_id(),
        result.exchange_id(),
        result.remain_volume(),
        result.target_px(),
        0
    };

    auto & orders = target_volume > 0 ? bid_orders_ : ask_orders_;
    unique_lock<recursive_mutex> lock(mutex_);
    orders[result.local_id()] = order_info;
}

void order_handler_t::remove_order(uint64_t local_id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    if (bid_orders_.find(local_id)!=bid_orders_.end())
    {
        bid_orders_.erase(local_id);
        logger_t::info("[remove_order]: remove bid {} remain {}",
                       local_id, bid_orders_.size());
    }
    else if (ask_orders_.find(local_id)!=ask_orders_.end())
    {
        ask_orders_.erase(local_id);
        logger_t::info("[remove_order]: remove ask {} remain {}",
                       local_id, ask_orders_.size());
    }
    else
    {
        logger_t::erro("[remove_order]: CANNOT find local id {}",
                       local_id);
    }
}
                      
void order_handler_t::gfd_limit_order(
    uint64_t timestamp,
    int64_t volume,
    double price)
{
    logger_t::info(
        "[smart_order_gfd]: "
        "orderNum: {} "
        "symbol: {} "
        "side: {} "
        "targetPrice: {} "
        "targetQty: {} "
        "md_timestamp: {} ",
        order_number_,
        contract_,
        (volume > 0 ? "BUY":"SELL"),
        price,
        volume,
        nano_to_string(timestamp));
    place_limit_order(timestamp, volume, price, place_order_t::GFD);
}

void order_handler_t::cancel_limit_order(uint64_t local_id)
{
    string exchange_id;
    double price;
    int64_t volume;
    if (bid_orders_.find(local_id)!=bid_orders_.end())
    {
        exchange_id = bid_orders_[local_id].exchange_id;
        price = bid_orders_[local_id].price;
        volume = bid_orders_[local_id].volume;
    }
    else if (ask_orders_.find(local_id)!=ask_orders_.end())
    {
        exchange_id = ask_orders_[local_id].exchange_id;
        price = ask_orders_[local_id].price;
        volume = ask_orders_[local_id].volume;
    }
    else
    {
        logger_t::erro("[cancel_order]: "
                       "cannot find local_id {}",
                       local_id);
        return;
    }
    logger_t::info("[cancel_order]: "
                   "local_id {} exchange_id {} "
                   "contract {} price {} volume {}",
                   local_id,
                   exchange_id,
                   contract_,
                   price,
                   volume);
                   
    ++cancel_count_;
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = {msg_t::ABT_ORD, &cancel};

    trade_server_->send(msg, shared_from_this());
}

std::string order_handler_t::get_tag()
{
    return tag_;
}

std::string order_handler_t::get_strat()
{
    return strat_name_;
}

std::string order_handler_t::get_contract()
{
    return contract_;
}

double order_handler_t::get_ticksize()
{
    return ticksize_;
}

void order_handler_t::log()
{
    unique_lock<recursive_mutex> lock(mutex_);
    for (auto & it : bid_orders_)
    {
        logger_t::info("[bid_orders]: "
                       "contract {} local_id {} exchange_id {} price {} volume {} stat {}",
                       contract_,
                       it.second.local_id,
                       it.second.exchange_id,
                       it.second.price,
                       it.second.volume,
                       it.second.stat);
    }
    for (auto & it : ask_orders_)
    {
        logger_t::info("[ask_orders]: "
                       "contract {} local_id {} exchange_id {} price {} volume {} stat {}",
                       contract_,
                       it.second.local_id,
                       it.second.exchange_id,
                       it.second.price,
                       it.second.volume,
                       it.second.stat);
    }
}
void order_handler_t::cancel_all_orders()
{
    cancel_all_bids();
    cancel_all_asks();
}

void order_handler_t::cancel_all_bids()
{
    unique_lock<recursive_mutex> lock(mutex_);
    for (auto & it : bid_orders_)
    {
        it.second.stat = -1;
        cancel_limit_order(it.first);
    }
}

void order_handler_t::cancel_all_asks()
{
    unique_lock<recursive_mutex> lock(mutex_);
    for (auto & it : ask_orders_)
    {
        it.second.stat = -1;
        cancel_limit_order(it.first);
    }
}


void order_handler_t::cancel_orders(
    bool is_bid, bool is_greater, double price)
{
    auto & orders = (is_bid ? bid_orders_ : ask_orders_);
    unique_lock<recursive_mutex> lock(mutex_);
    for (auto & it : orders)
    {
        if ((is_greater &&
             round(it.second.price/ticksize_)>round(price/ticksize_))
            ||
            (!is_greater &&
             round(it.second.price/ticksize_)<round(price/ticksize_)))
        {
            it.second.stat = -1;
            cancel_limit_order(it.first);
        }
    }
}

void order_handler_t::cancel_bid_orders(double best_bid)
{
    cancel_orders(true, true, best_bid);
}

void order_handler_t::cancel_ask_orders(double best_ask)
{
    cancel_orders(false, false, best_ask);
}

bool order_handler_t::has_bid()
{
    return !bid_orders_.empty();
}

bool order_handler_t::has_bid(double bid)
{
    unique_lock<recursive_mutex> lock(mutex_);
    for (auto & it : bid_orders_)
    {
        if (round(it.second.price/ticksize_)>=round(bid/ticksize_))
        {
            return true;
        }
    }
    return false;
}

bool order_handler_t::has_ask()
{
    return !ask_orders_.empty();
}

bool order_handler_t::has_order()
{
    return has_ask() || has_bid();
}

bool order_handler_t::has_ask(double ask)
{
    unique_lock<recursive_mutex> lock(mutex_);
    for (auto & it : ask_orders_)
    {
        if (round(it.second.price/ticksize_)<=round(ask/ticksize_))
        {
            return true;
        }
    }
    return false;
}

static double _pick_price(
        int64_t volume,
        const ploutus::signal::market_data_t * md,
        double ticksize)
{
    assert(md);
    return volume > 0 
        ? md->ask[0].price+2*ticksize
        : md->bid[0].price-2*ticksize;
}

// buy at ask1 + 2 ticks
// sell at bid1 - 2 ticks
void order_handler_t::smart_market_order(
    uint64_t timestamp,
    int64_t volume)
{
    auto adjust_price = _pick_price(volume, market_data_, ticksize_);
    //TODA check max/min 
    logger_t::info(
        "[smart_order_market]: "
        "orderNum: {} "
        "symbol: {} "
        "side: {} "
        "mktPrice: {} "
        "adjustPrice: {} "
        "tragetQty: {} "
        "md_timestamp: {}",
        order_number_,
        contract_,
        (volume > 0 ? "BUY":"SELL"),
        _pick_price(volume, market_data_, ticksize_),
        adjust_price,
        volume,
        nano_to_string(timestamp));

    place_limit_order(timestamp, volume, adjust_price, place_order_t::IOC);
}

// buy at ask1
// sell at bid1
void order_handler_t::smart_limit_order(
    uint64_t timestamp,
    int64_t volume)
{
    auto price = _pick_price(volume, market_data_, ticksize_);
    logger_t::info(
        "[smart_limit_order]: "
        "orderNum: {} "
        "symbol: {} "
        "side: {} "
        "targetPrice: {} "
        "tragetQty: {} "
        "md_timestamp: {}",
        order_number_,
        contract_,
        (volume > 0 ? "BUY":"SELL"),
        price,
        volume,
        nano_to_string(timestamp));

    place_limit_order(timestamp, volume, price, place_order_t::IOC);
}

// buy at ask1
// sell at bid1
void order_handler_t::aggressive_limit_order(
    uint64_t timestamp,
    int64_t volume)
{
    auto md = market_data_;
    int bv = md->bid[0].volume;
    int av = md->ask[0].volume;
    double bp = md->bid[0].price;
    double ap = md->ask[0].price;
    bool one_more_tick_sell = (abs(volume)>bv || abs(volume)>(bv*bv)/av);
    bool one_more_tick_buy  = (abs(volume)>av || abs(volume)>(av*av)/bv);
    double adjust_price =
        (volume > 0) ? ((one_more_tick_buy) ? ap+ticksize_ : ap):
        ((one_more_tick_sell)? bp-ticksize_ : bp);

    logger_t::info(
        "[aggresive_limit_order]: "
        "orderNum: {} "
        "symbol: {} "
        "side: {} "
        "mktPrice: {} "
        "adjustPrice: {} "
        "tragetQty: {} "
        "md_timestamp: {}",
        order_number_,
        contract_,
        (volume > 0 ? "BUY":"SELL"),
        _pick_price(volume, market_data_, ticksize_),
        adjust_price,
        volume,
        nano_to_string(timestamp));

    place_limit_order(timestamp, volume, adjust_price, place_order_t::IOC);
}

void order_handler_t::place_limit_order(
    uint64_t timestamp,
    int64_t volume,
    double price,
    time_cond_t time_cond)
{
    position_monitor_->on_order_placed(volume, price);
    last_order_time_ = timestamp;
    place_order_t new_order;
    new_order.set_timestamp(timestamp);
    new_order.set_contract(contract_);
    new_order.set_price(price);
    new_order.set_volume(volume);
    new_order.set_time_condition(time_cond);
    new_order.set_market_order(true);
    msg_t msg = {msg_t::PLC_ORD, &new_order};

    trade_server_->send(msg, shared_from_this());
}
    
uint64_t order_handler_t::get_last_order_time()
{
    return last_order_time_;
}

uint64_t order_handler_t::get_order_number()
{
    return order_number_;
}

uint64_t order_handler_t::get_cancel_count()
{
    return cancel_count_;
}
