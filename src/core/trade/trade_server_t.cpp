/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t（Ts）实现 — 策略下单/撤单与 Td 之间的 local_id 映射与风控链。
 *
 * 链路：策略 PLC_ORD → register_strategy 对应 receptor
 *   → strategy_manager → self_trade_checker → order_manage → position_manage → Td
 *   → ORD_STS 沿原路返回（策略 local_id ↔ Ts/Td id，见 TRADE_SERVER.md）。
 */

#include "order_manage_t.h"
#include "trade_server_t.h"
#include "self_trade_checker_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_op_t.h"

#include <deque>

using namespace ploutus::trade;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_customercapital_t;
using ploutus::protobuf::order_result_op_t;
using ploutus::protobuf::batch_place_order_t;

namespace
{
    const char* msg_type_name(const int type)
    {
        switch (type)
        {
            case msg_t::PLC_ORD: 
                return "PLC_ORD";
            case msg_t::BAT_PLC_ORD: 
                return "BAT_PLC_ORD";
            case msg_t::ABT_ORD: 
                return "ABT_ORD";
            case msg_t::EXT_ABT: 
                return "EXT_ABT";
            case msg_t::ORD_STS: 
                return "ORD_STS";
            case msg_t::QUE_ORD: 
                return "QUE_ORD";
            case msg_t::POS_STS: 
                return "POS_STS";
            case msg_t::CUSCAP_STS: 
                return "CUSCAP_STS";
            default: 
                return "UNKNOWN";
        }
    }

    const char* order_status_name(const order_result_t::status_t status)
    {
        switch (status)
        {
            case order_result_t::NEW:     
                return "NEW";
            case order_result_t::ACCEPT:  
                return "ACCEPT";
            case order_result_t::FILLED:  
                return "FILLED";
            case order_result_t::PARTIAL: 
                return "PARTIAL";
            case order_result_t::CANCEL:  
                return "CANCEL";
            case order_result_t::REJECT:  
                return "REJECT";
            default: 
                return "UNKNOWN";
        }
    }
}

trade_server_t::trade_server_t(std::shared_ptr<sender_i> td, bool allow_close_today) 
    : td_(td), pm_(position_manage_t::new_position_manager(allow_close_today))
{
    auto om = order_manage_t::new_order_manager(pm_);
    auto sc = self_trade_checker_t::new_self_trade_checker(om);
    sm_ = strategy_manager_t::new_strategy_manager(sc);
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server(std::shared_ptr<sender_i> td, bool allow_close_today)
{
    return std::shared_ptr<trade_server_t>(new trade_server_t(td, allow_close_today));
}

trade_server_t::~trade_server_t()
{
}

static thread_local uint64_t _id;
static thread_local std::deque<uint64_t> _pending_new_ids;

void trade_server_t::register_strategy(const std::string& name, std::shared_ptr<receptor_i> receptor)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    strat_name2strat_[name] = receptor;
    PLOUTUS_LOGI("register_strategy strategy={}", name);
}

std::shared_ptr<receptor_i> trade_server_t::get_strategy(const std::string& name)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto it = strat_name2strat_.find(name);
    if (it == strat_name2strat_.end())
    {
        return {};
    }
    return it->second;
}

void trade_server_t::init_query()
{
    PLOUTUS_LOGI("init_query send msg=QUE_ORD kind=POSITION");
    auto query = protobuf::query_order_t();
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);
    msg_t msg = {msg_t::QUE_ORD, &query};
    td_->send(msg, shared_from_this());
}

void trade_server_t::send_init_customer_capital_query()
{
    PLOUTUS_LOGI("init_query send msg=QUE_ORD kind=CUSTOMERCAPITAL");
    auto query = protobuf::query_order_t();
    query.set_contract("");
    query.set_kind(query_order_t::CUSTOMERCAPITAL);
    msg_t msg = {msg_t::QUE_ORD, &query};
    td_->send(msg, shared_from_this());
}

/**
 * 策略侧消息入口：PLC_ORD 分配纳秒 local_id 并过 sm_ 风控链；
 * ABT_ORD 映射 strategy_local_id → td_local_id；ORD_STS 从 Td 回传后路由至策略 receptor。
 */
void trade_server_t::send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    if (msg.type == protobuf::msg_t::ABT_ORD)
    {
        auto cancel = *static_cast<cancel_order_t*>(msg.buf);
        const auto strat_local_id = cancel.local_id();
        cancel.set_local_id(rget_id(cancel.local_id()));

        PLOUTUS_LOGI("send msg=ABT_ORD strategy_local_id={} td_local_id={} exchange_id={}", strat_local_id, cancel.local_id(), cancel.exchange_id());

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
        auto& order_result = static_cast<order_result_op_t&>(get_result(_id));
        auto& place_order = *static_cast<place_order_t*>(msg.buf);
        order_result.init(place_order, _id, now);
        sm_->add(_id, receptor);

        PLOUTUS_LOGI("send msg=PLC_ORD local_id={} contract={} volume={} price={} direction={} time_condition={}",
            _id, place_order.contract(), place_order.volume(), place_order.price(), place_order.direction(), place_order.time_condition());

        if (!sm_->place_order(place_order, order_result))
        {
            assert(order_result.done());
            assert(order_result.reason() != order_result_t::NO_ERROR);
            PLOUTUS_LOGW("place rejected local_id={} contract={} reason={}", _id, place_order.contract(), order_result.reason());
            receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
            del_result(_id);
            return;
        }
        td_->send(msg, shared_from_this());
        PLOUTUS_LOGD("forwarded msg=PLC_ORD local_id={} to td", _id);
    }
    else if (msg.type == protobuf::msg_t::BAT_PLC_ORD)
    {
        auto& batch = *static_cast<batch_place_order_t*>(msg.buf);
        auto now = calendar_time_t::local_time().nano_since_epoch();
        _pending_new_ids.clear();

        int accepted = 0;
        for (int i = 0; i < batch.order_list_size(); ++i)
        {
            auto& place_order = *batch.mutable_order_list(i);
            _id = now + static_cast<uint64_t>(i);
            auto& order_result = static_cast<order_result_op_t&>(get_result(_id));
            order_result.init(place_order, _id, now);
            sm_->add(_id, receptor);
            PLOUTUS_LOGD("batch[{}] local_id={} contract={} volume={} price={}", i, _id, place_order.contract(), place_order.volume(), place_order.price());

            if (!sm_->place_order(place_order, order_result))
            {
                PLOUTUS_LOGW("batch place rejected idx={} local_id={} contract={} reason={}", i, _id, place_order.contract(), order_result.reason());
                receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
                del_result(_id);
                continue;
            }

            if (accepted != i)
            {
                batch.mutable_order_list(accepted)->CopyFrom(place_order);
            }
            _pending_new_ids.push_back(_id);
            ++accepted;
        }

        while (batch.order_list_size() > accepted)
        {
            batch.mutable_order_list()->RemoveLast();
        }
        batch.set_order_count(accepted);

        if (accepted == 0)
        {
            return;
        }
        td_->send(msg, shared_from_this());
        PLOUTUS_LOGI("send msg=BAT_PLC_ORD accepted={}", accepted);
    }
    else if(msg.type == protobuf::msg_t::QUE_ORD)
    {
        PLOUTUS_LOGD("forward msg=QUE_ORD");
        td_->send(msg, receptor);
    }
    else
    {
        PLOUTUS_LOGD("msg type{}", msg.type);
        return;
    }
}

void trade_server_t::recv(const protobuf::msg_t& msg)
{
    if (msg.type == protobuf::msg_t::ORD_STS)
    {
        auto& from_result = *static_cast<const order_result_t*>(msg.buf);
        auto from_id = from_result.local_id();
        PLOUTUS_LOGI("recv msg=ORD_STS td_local_id={} status={} contract={} done={}", from_id, order_status_name(from_result.status()), from_result.contract(), from_result.done());

        if (from_result.status() == order_result_t::NEW)
        {
            uint64_t to_id = _id;
            if (!_pending_new_ids.empty())
            {
                to_id = _pending_new_ids.front();
                _pending_new_ids.pop_front();
            }
            map_id(from_id, to_id);
            PLOUTUS_LOGI("map_id td_local_id={} strategy_local_id={}", from_id, to_id);
            return;
        }

        if (!know_id(from_id))
        {
            PLOUTUS_LOGW("recv msg=ORD_STS unknown td_local_id={} status={} contract={}", from_id, order_status_name(from_result.status()), from_result.contract());
            return;
        }
        auto id = get_id(from_id);
        PLOUTUS_LOGD("ord_id_map td_local_id={} strategy_local_id={}", from_id, id);

        auto& order_result = get_result(id);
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
            PLOUTUS_LOGI("order done strategy_local_id={} status={} contract={}", id, order_status_name(order_result.status()), order_result.contract());
            clean_idmap(from_id);
            del_result(id);
        }
    }
    else if (msg.type == protobuf::msg_t::POS_STS)
    {
        // query once only
        if (query_pos_.exchange(true))
        {
            PLOUTUS_LOGD("recv msg=POS_STS duplicate ignored");
            return;
        }

        auto& position = *static_cast<const query_position_t*>(msg.buf);
        if (position.has_succeed() && !position.succeed())
        {
            PLOUTUS_LOGE("recv msg=POS_STS query failed");
        }
        else
        {
            PLOUTUS_LOGI("recv msg=POS_STS entries={}", position.info_size());
            sm_->on_position(position);
        }

        if (init_query_awaiting_capital_.exchange(false))
        {
            send_init_customer_capital_query();
        }
    }
    else if (msg.type == protobuf::msg_t::CUSCAP_STS)
    {
        // query once only
        if (query_cap_.exchange(true))
        {
            PLOUTUS_LOGD("recv msg=CUSCAP_STS duplicate ignored");
            return;
        }
        
        auto& capital = *static_cast<const query_customercapital_t*>(msg.buf);
        if (capital.has_succeed() && !capital.succeed())
        {
            PLOUTUS_LOGE("recv msg=CUSCAP_STS query failed");
            return;
        }
        PLOUTUS_LOGI("recv msg=CUSCAP_STS");
        sm_->on_capital(capital);
    }
    else
    {
        PLOUTUS_LOGW("recv unexpected msg={}", msg_type_name(msg.type));
    }
}

order_result_t& trade_server_t::get_result(const uint64_t id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    return id2result_[id];
}

void trade_server_t::del_result(const uint64_t id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    id2result_.erase(id);
}

bool trade_server_t::know_id(const uint64_t from_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    return idmap_.find(from_id) != idmap_.end();
}

void trade_server_t::map_id(const uint64_t from_id, const uint64_t to_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    idmap_[from_id] = to_id;
    ridmap_[to_id] = from_id;
}

uint64_t trade_server_t::get_id(const uint64_t from_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    return idmap_[from_id];
}

uint64_t trade_server_t::rget_id(const uint64_t to_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    return ridmap_[to_id];
}

void trade_server_t::clean_idmap(const uint64_t from_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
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

void trade_server_t::print_positions(const std::string& contract)
{
    pm_->print_positions(contract);
}

void trade_server_t::reset_margin(long diff)
{
    pm_->reset_margin(diff);
}

