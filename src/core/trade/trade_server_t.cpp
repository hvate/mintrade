/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t（Ts）实现 — 策略下单/撤单与 Td 之间的 local_id 映射与风控链。
 *
 * 线程：单 receptor 线程驱动 send/recv（非线程安全）；mutex_ 仅防同线程嵌套可重入。
 * 详见 trade_server_t.h 类注释与 docs/TRADE_SERVER.md §线程与并发。
 *
 * 链路：策略 PLC_ORD → send(..., receptor) → sm_->place_order 风控链
 *   → 通过后 sm_->add(local_id, receptor) → Td
 *   → ORD_STS 沿 sm_ 按 local_id 回传至 send 时登记的 receptor（见 TRADE_SERVER.md）。
 */

#include "trade_server_t.h"
#include "order_manager_t.h"
#include "self_trade_checker_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_op_t.h"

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
using ploutus::protobuf::order_result_op_t;
using ploutus::protobuf::batch_place_order_t;
using ploutus::protobuf::query_customercapital_t;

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
} // namespace

trade_server_t::trade_server_t(std::shared_ptr<sender_i> td, bool allow_close_today) 
  : td_(td)
{
    auto om = order_manager_t::new_order_manager(nullptr);
    auto sc = self_trade_checker_t::new_self_trade_checker(om);
    pm_ = position_manager_t::new_position_manager(allow_close_today, sc);
    sm_ = strategy_manager_t::new_strategy_manager(pm_);
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server(std::shared_ptr<sender_i> td, bool allow_close_today)
{
    return std::shared_ptr<trade_server_t>(new trade_server_t(std::move(td), allow_close_today));
}

trade_server_t::~trade_server_t()
{
}

void trade_server_t::push_pending_single(const uint64_t id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    pending_map_ctx_t ctx;
    ctx.kind = pending_map_ctx_t::SINGLE;
    ctx.single_id = id;
    pending_stack_.push_back(std::move(ctx));
}

void trade_server_t::push_pending_batch(std::deque<uint64_t> ids)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    pending_map_ctx_t ctx;
    ctx.kind = pending_map_ctx_t::BATCH;
    ctx.batch_ids = std::move(ids);
    pending_stack_.push_back(std::move(ctx));
}

void trade_server_t::pop_pending()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (!pending_stack_.empty())
    {
        pending_stack_.pop_back();
    }
}

bool trade_server_t::consume_pending_new_id(uint64_t& to_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (pending_stack_.empty())
    {
        return false;
    }

    auto& top = pending_stack_.back();
    if (top.kind == pending_map_ctx_t::BATCH)
    {
        if (top.batch_ids.empty())
        {
            return false;
        }

        to_id = top.batch_ids.front();
        top.batch_ids.pop_front();
    }
    else
    {
        to_id = top.single_id;
    }
    return true;
}

void trade_server_t::register_strategy(const std::string& name, std::shared_ptr<receptor_i> receptor)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    strat_name2strat_[name] = receptor;
    PLOUTUS_LOGI("register_strategy strategy={}", name);
}

bool trade_server_t::has_receptor_for_test(const uint64_t id)
{
    return sm_->has_receptor_for_test(id);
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

void trade_server_t::warn_if_unregistered_receptor(std::shared_ptr<receptor_i> receptor)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (strat_name2strat_.empty())
    {
        return;
    }

    for (const auto& kv : strat_name2strat_)
    {
        if (kv.second == receptor)
        {
            return;
        }
    }
    PLOUTUS_LOGW("send uses receptor not matching any register_strategy entry; routing uses per-send receptor only");
}

void trade_server_t::init_query()
{
    query_pos_.store(false);
    query_cap_.store(false);
    init_query_awaiting_capital_.store(true);
    PLOUTUS_LOGI("init_query send msg=QUE_ORD kind=POSITION");

    auto query = protobuf::query_order_t();
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_->send(msg, shared_from_this());
}

void trade_server_t::send_init_customer_capital_query()
{
    PLOUTUS_LOGI("init_query send msg=QUE_ORD kind=CUSTOMERCAPITAL");
    auto query = protobuf::query_order_t();
    query.set_contract("");
    query.set_kind(query_order_t::CUSTOMERCAPITAL);
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_->send(msg, shared_from_this());
}

/**
 * 策略侧消息入口：PLC_ORD 分配纳秒 local_id 并过 sm_ 风控链；
 * ABT_ORD 映射 strategy_local_id → td_local_id；ORD_STS 从 Td 回传后经 sm_ 按 local_id 路由至 send 时登记的 receptor。
 */
void trade_server_t::send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    if (msg.type == protobuf::msg_t::ABT_ORD)
    {
        auto cancel = *static_cast<cancel_order_t*>(msg.buf);
        const auto strat_local_id = cancel.local_id();
        uint64_t td_local_id = 0;

        if (!rget_id(strat_local_id, td_local_id))
        {
            PLOUTUS_LOGW("cancel rejected unmapped strategy_local_id={} exchange_id={}", strat_local_id, cancel.exchange_id());

            order_result_op_t reject_result;
            {
                std::unique_lock<std::recursive_mutex> lock(mutex_);
                auto it = id2result_.find(strat_local_id);
                if (it != id2result_.end())
                {
                    reject_result = static_cast<order_result_op_t&>(it->second);
                }
                else
                {
                    reject_result.set_local_id(strat_local_id);
                    reject_result.set_exchange_id(cancel.exchange_id());
                    reject_result.set_contract("");
                    reject_result.set_target_vo(0);
                    reject_result.set_target_px(0.0);
                    reject_result.set_remain_volume(0);
                    reject_result.set_filled_volume(0);
                    reject_result.set_cancel_volume(0);
                    reject_result.set_direction(place_order_t::OPEN);
                    reject_result.set_time_condition(place_order_t::IOC);
                }
            }

            reject_result.set_local_id(strat_local_id);
            reject_result.set_status(order_result_t::REJECT);
            reject_result.set_done(true);

            msg_t ack = { msg_t::ORD_STS, &reject_result };
            receptor->recv(ack);
            return;
        }

        cancel.set_local_id(td_local_id);
        PLOUTUS_LOGI("send msg=ABT_ORD strategy_local_id={} td_local_id={} exchange_id={}", strat_local_id, cancel.local_id(), cancel.exchange_id());

        msg_t msg = { msg_t::ABT_ORD, &cancel };
        td_->send(msg, shared_from_this());
    }
    else if (msg.type == protobuf::msg_t::EXT_ABT)
    {
        // external cancel, No related id mapping in TS, just forward msg
        td_->send(msg, receptor);
    }
    else if (msg.type == protobuf::msg_t::PLC_ORD)
    {
        const auto now = calendar_time_t::local_time().nano_since_epoch();
        const uint64_t id = now;
        auto& place_order = *static_cast<place_order_t*>(msg.buf);
        auto& order_result = static_cast<order_result_op_t&>(get_result(id));
        order_result.init(place_order, id, now);
        warn_if_unregistered_receptor(receptor);

        PLOUTUS_LOGI("send msg=PLC_ORD local_id={} contract={} volume={} price={} direction={} time_condition={}",
            id, place_order.contract(), place_order.volume(), place_order.price(), place_order.direction(), place_order.time_condition());

        if (!sm_->place_order(place_order, order_result))
        {
            assert(order_result.done());
            assert(order_result.status() == order_result_t::REJECT);
            assert(order_result.reason() != order_result_t::NO_ERROR);
            PLOUTUS_LOGW("place rejected local_id={} contract={} reason={}", id, place_order.contract(), order_result.reason());

            msg_t ack = { msg_t::ORD_STS, &order_result };
            receptor->recv(ack);
            del_result(id);
            return;
        }

        sm_->add(id, receptor);
        push_pending_single(id);
        td_->send(msg, shared_from_this());
        pop_pending();
        PLOUTUS_LOGD("forwarded msg=PLC_ORD local_id={} to td", id);
    }
    else if (msg.type == protobuf::msg_t::BAT_PLC_ORD)
    {
        std::deque<uint64_t> pending_ids;
        auto& batch = *static_cast<batch_place_order_t*>(msg.buf);
        const auto now = calendar_time_t::local_time().nano_since_epoch();

        int accepted = 0;
        for (int i = 0; i < batch.order_list_size(); ++i)
        {
            auto& place_order = *batch.mutable_order_list(i);
            const uint64_t id = now + static_cast<uint64_t>(i);
            auto& order_result = static_cast<order_result_op_t&>(get_result(id));
            order_result.init(place_order, id, now);
            warn_if_unregistered_receptor(receptor);
            PLOUTUS_LOGD("batch[{}] local_id={} contract={} volume={} price={}", i, id, place_order.contract(), place_order.volume(), place_order.price());

            if (!sm_->place_order(place_order, order_result))
            {
                PLOUTUS_LOGW("batch place rejected idx={} local_id={} contract={} reason={}", i, id, place_order.contract(), order_result.reason());
                msg_t ack = { msg_t::ORD_STS, &order_result };
                receptor->recv(ack);
                del_result(id);
                continue;
            }

            sm_->add(id, receptor);

            if (accepted != i)
            {
                batch.mutable_order_list(accepted)->CopyFrom(place_order);
            }

            pending_ids.push_back(id);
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

        push_pending_batch(std::move(pending_ids));
        td_->send(msg, shared_from_this());
        pop_pending();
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
            uint64_t to_id = 0;
            if (!consume_pending_new_id(to_id))
            {
                PLOUTUS_LOGW("recv msg=ORD_STS NEW td_local_id={} no pending strategy id", from_id);
                return;
            }

            map_id(from_id, to_id);
            PLOUTUS_LOGI("map_id td_local_id={} strategy_local_id={}", from_id, to_id);
            return;
        }

        std::unique_lock<std::recursive_mutex> lock(mutex_);
        auto it = idmap_.find(from_id);
        if (it == idmap_.end())
        {
            PLOUTUS_LOGW("recv msg=ORD_STS unknown td_local_id={} status={} contract={}", from_id, order_status_name(from_result.status()), from_result.contract());
            return;
        }
        auto id = it->second;
        lock.unlock();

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
        if (query_pos_.load())
        {
            PLOUTUS_LOGD("recv msg=POS_STS duplicate ignored");
            return;
        }

        auto& position = *static_cast<const query_position_t*>(msg.buf);
        if (position.has_succeed() && !position.succeed())
        {
            PLOUTUS_LOGE("recv msg=POS_STS query failed");
            if (init_query_awaiting_capital_.exchange(false))
            {
                send_init_customer_capital_query();
            }
            return;
        }

        query_pos_.store(true);
        PLOUTUS_LOGI("recv msg=POS_STS entries={}", position.info_size());
        sm_->on_position(position);

        if (init_query_awaiting_capital_.exchange(false))
        {
            send_init_customer_capital_query();
        }
    }
    else if (msg.type == protobuf::msg_t::CUSCAP_STS)
    {
        if (query_cap_.load())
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

        query_cap_.store(true);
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
    auto it = idmap_.find(from_id);
    if (it == idmap_.end())
    {
        PLOUTUS_LOGW("trade_server_t::get_id: from_id {} not found", from_id);
        return 0;
    }
    return it->second;
}

bool trade_server_t::rget_id(const uint64_t to_id, uint64_t& from_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto it = ridmap_.find(to_id);
    if (it == ridmap_.end())
    {
        return false;
    }

    from_id = it->second;
    return true;
}

void trade_server_t::clean_idmap(const uint64_t from_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto it = idmap_.find(from_id);
    if (it != idmap_.end())
    {
        ridmap_.erase(it->second);
        idmap_.erase(it);
    }
}

void trade_server_t::reload_config()
{
    pm_->reload_config();
}

void trade_server_t::reload_position()
{
    pm_->reload_position();
    query_pos_.store(false);
    query_cap_.store(false);
}

void trade_server_t::print_positions(const std::string& contract)
{
    pm_->print_positions(contract);
}

void trade_server_t::reset_margin(long diff)
{
    pm_->reset_margin(diff);
}

void trade_server_t::update_price_limits(const std::string& contract, double max_price, double min_price)
{
    pm_->update_price_limits(contract, max_price, min_price);
}

