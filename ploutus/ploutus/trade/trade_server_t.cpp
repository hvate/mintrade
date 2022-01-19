/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#include "trade_server_t.h"

#include "../../log/logger_t.h"
#include "../time/calendar_time_t.h"
#include "../protobuf/utils.h"
#include "../protobuf/order_result_op_t.h"

#include "position_manage_t.h"
#include "self_trade_checker_t.h"
#include "order_manage_t.h"

#include <thread>
#include <cassert>
#include <chrono>

using namespace ploutus::trade;
using ploutus::log::logger_t;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_customercapital_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::order_result_op_t;
using ploutus::protobuf::msg_t;

using std::string;
using std::this_thread::sleep_for;
using std::chrono::seconds;
using std::shared_ptr;
using std::unique_lock;
using std::recursive_mutex;
using std::map;

static const char * const _LOG = "[TradeServer]: ";

trade_server_t::trade_server_t(shared_ptr<sender_i> td, bool allow_close_today) :
    td_(td)
{
    logger_t::info("{} Initializing...", _LOG);

    pm_ = position_manage_t::new_position_manager(allow_close_today);
    auto om = order_manage_t::new_order_manager(pm_);
    //auto sc = self_trade_checker_t::new_self_trade_checker(om);
    sm_ = strategy_manager_t::new_strategy_manager(om);
}

shared_ptr<trade_server_t> trade_server_t::new_trade_server(
    shared_ptr<sender_i> td, bool allow_close_today)
{
    return shared_ptr<trade_server_t>(new trade_server_t(td, allow_close_today));
}

trade_server_t::~trade_server_t()
{
}

static thread_local uint64_t _id;

void trade_server_t::init_query()
{
    auto query = protobuf::query_order_t();
    query.set_contract("");
    query.set_kind(protobuf::query_order_t::POSITION);
    msg_t msg = {msg_t::QUE_ORD, &query};
    td_->send(msg, shared_from_this());
    sleep_for(seconds(1));
    query.set_kind(protobuf::query_order_t::CUSTOMERCAPITAL);
    msg = {msg_t::QUE_ORD, &query};
    td_->send(msg, shared_from_this());
}

void trade_server_t::send(protobuf::msg_t & msg, shared_ptr<receptor_i> receptor)
{
    if (msg.type == protobuf::msg_t::ABT_ORD)
    {
        logger_t::verbose("{} cancel order ", _LOG);
        auto cancel = *static_cast<cancel_order_t*>(msg.buf);
        cancel.set_local_id(rget_id(cancel.local_id()));
        msg_t msg = {msg_t::ABT_ORD, &cancel};
        td_->send(msg, shared_from_this());
    }
    else if (msg.type == protobuf::msg_t::EXT_ABT)
    {
        // external cancel, No related id mapping in TS, just forward msg
        td_->send(msg, receptor);
    }
    else if (msg.type == protobuf::msg_t::PLC_ORD)
    {
        auto now = _id = calendar_time_t::local_time().nano_since_epoch();
        auto & order_result = static_cast<order_result_op_t&>(get_result(_id));
        auto & place_order = *static_cast<place_order_t*>(msg.buf);
        order_result.init(place_order, _id, now);
        sm_->add(_id, receptor);
        logger_t::verbose("{} [order info] time: {}, contract: {}, volume: {}, price: {}, direction: {}, time_condition: {}", _LOG, now, place_order.contract(), place_order.volume(), place_order.price(), place_order.direction(), place_order.time_condition());
        if (!sm_->place_order(place_order, order_result))
        {
            assert(order_result.done());
            assert(order_result.reason() != order_result_t::NO_ERROR);
            receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
            del_result(_id);
            return;
        }
        //receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
        td_->send(msg, shared_from_this());
        logger_t::verbose("{} order placed successfully", _LOG);
    }
    else if (msg.type == protobuf::msg_t::BAT_PLC_ORD)
    {
        /*
        auto now = _id = calendar_time_t::local_time().nano_since_epoch();
        auto & order_result = static_cast<order_result_op_t&>(get_result(_id));
        auto & place_order = *static_cast<place_order_t*>(msg.buf);
        order_result.init(place_order, _id, now);
        sm_->add(_id, receptor);
        if (!sm_->place_order(place_order, order_result))
        {
            assert(order_result.done());
            assert(order_result.reason() != order_result_t::NO_ERROR);
            receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
            del_result(_id);
            return;
        }
        //receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
        td_->send(msg, shared_from_this());
        logger_t::verbose("{} order placed successfully", _LOG);
        */
        td_->send(msg, receptor);
    }
    else if(msg.type == protobuf::msg_t::QUE_ORD)
    {
        td_->send(msg, receptor);
    }
}

void trade_server_t::recv(const protobuf::msg_t & msg)
{
    //assert(msg.type == protobuf::msg_t::ORD_STS);
    if (msg.type == protobuf::msg_t::ORD_STS)
    {
        auto & from_result = *static_cast<const order_result_t*>(msg.buf);

        auto from_id = from_result.local_id();
        logger_t::verbose("{} recv order sts id {} status {}",
                       _LOG, from_id, from_result.status());
        if (from_result.status()==order_result_t::NEW)
        {
            map_id(from_id, _id);
            return;
        }
        if (!know_id(from_id))
        {
            return;
        }
        auto id = get_id(from_id);
        logger_t::verbose("{} ord id mapping {}->{}",
                          _LOG, from_id, id);
        auto & order_result = get_result(id);
        double avg_filled_px = order_result.avg_filled_px();
        order_result = from_result;
        order_result.set_local_id(id);
        // td does not save avg_filled_px
        // avg_filled_px from td is always 0.0
        // we need to load old value
        order_result.set_avg_filled_px(avg_filled_px);
        sm_->on_result(order_result);
        if (order_result.done())
        {
            clean_idmap(from_id);
            del_result(id);
        }
    }
    else if (msg.type == protobuf::msg_t::POS_STS)
    {
        // query once only
        if (query_pos_) return;
        query_pos_ = true;
        auto & position = *static_cast<const query_position_t*>(msg.buf);
        sm_->on_position(position);
    }
    else if (msg.type == protobuf::msg_t::CUSCAP_STS)
    {
        // query once only
        if (query_cap_) return;
        query_cap_ = true;
        auto & capital = *static_cast<const query_customercapital_t*>(msg.buf);
        sm_->on_capital(capital);
    }
}

order_result_t & trade_server_t::get_result(const uint64_t id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    return id2result_[id];
}

void trade_server_t::del_result(const uint64_t id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    id2result_.erase(id);
}

bool trade_server_t::know_id(const uint64_t from_id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    return idmap_.find(from_id) != idmap_.end();
}

void trade_server_t::map_id(const uint64_t from_id, const uint64_t to_id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    idmap_[from_id] = to_id;
    ridmap_[to_id] = from_id;
}

uint64_t trade_server_t::get_id(const uint64_t from_id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    return idmap_[from_id];
}

uint64_t trade_server_t::rget_id(const uint64_t to_id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    return ridmap_[to_id];
}

void trade_server_t::clean_idmap(const uint64_t from_id)
{
    unique_lock<recursive_mutex> lock(mutex_);
    if (know_id(from_id))
    {
        ridmap_.erase(idmap_[from_id]);
        idmap_.erase(from_id);
    }
}

void trade_server_t::reload_config()
{
    pm_->reload_config();
}

void trade_server_t::reload_position()
{
    pm_->reload_position();
}

void trade_server_t::print_positions(const std::string & contract)
{
    pm_->print_positions(contract);
}

void trade_server_t::reset_margin(long diff)
{
    pm_->reset_margin(diff);
}
