/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.cpp — Ts 编排层实现。
 * send: 构造只读 view → rules.check → ledger.place → router.add → td_->send
 * recv: NEW 只 map_id；其余 ledger.apply → router.route
 *
 * 并发契约：每个 public 入口持同一把 recursive_mutex，覆盖完整业务原子边界。
 * 私有辅助函数不重复加锁；td_->send / receptor->recv 的同步重入由递归锁承接。
 */
#include "trade_server_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_op_t.h"

using namespace ploutus::trade;
using namespace ploutus::protobuf;
using ploutus::i::receptor_i;
using ploutus::time::calendar_time_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::order_result_op_t;
using ploutus::protobuf::batch_place_order_t;
using ploutus::protobuf::query_customercapital_t;

namespace
{
    const char* _LOG = "[trade_server]: ";

    order_result_t make_reject_result(const uint64_t id, const place_order_t& order, const order_result_t::reject_reason_t reason)
    {
        order_result_t result;
        result.set_local_id(id);
        result.set_status(order_result_t::REJECT);
        result.set_reason(reason);
        result.set_done(true);
        result.set_contract(order.contract());
        result.set_target_px(order.price());
        result.set_target_vo(order.volume());
        result.set_remain_volume(0);
        result.set_filled_volume(0);
        result.set_cancel_volume(0);
        result.set_direction(order.direction());
        result.set_time_condition(order.time_condition());
        return result;
    }
}

trade_server_t::trade_server_t(std::shared_ptr<i::sender_i> td, const bool allow_close_today)
  : td_(std::move(td)), allow_close_today_(allow_close_today)
{
    ledger_ = std::make_shared<order_ledger_t>(allow_close_today_);
    router_ = std::make_shared<order_router_t>();

    rules_.add(std::make_unique<price_limit_rule_t>());
    rules_.add(std::make_unique<max_size_rule_t>());
    rules_.add(std::make_unique<direction_rule_t>());
    rules_.add(std::make_unique<margin_rule_t>());
    rules_.add(std::make_unique<self_trade_rule_t>());
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server(std::shared_ptr<i::sender_i> td, const bool allow_close_today)
{
    return std::shared_ptr<trade_server_t>(new trade_server_t(std::move(td), allow_close_today));
}

trade_server_t::~trade_server_t()
{
}

void trade_server_t::push_pending_single(const uint64_t id)
{
    pending_map_ctx_t ctx;
    ctx.kind = pending_map_ctx_t::SINGLE;
    ctx.single_id = id;
    pending_stack_.push_back(std::move(ctx));
}

void trade_server_t::push_pending_batch(std::deque<uint64_t> ids)
{
    pending_map_ctx_t ctx;
    ctx.kind = pending_map_ctx_t::BATCH;
    ctx.batch_ids = std::move(ids);
    pending_stack_.push_back(std::move(ctx));
}

void trade_server_t::pop_pending()
{
    if (!pending_stack_.empty())
    {
        pending_stack_.pop_back();
    }
}

bool trade_server_t::consume_pending_new_id(uint64_t& to_id)
{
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

bool trade_server_t::has_receptor_for_test(const uint64_t id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    return router_->has_receptor_for_test(id);
}

void trade_server_t::init_query()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    query_pos_.store(false);
    query_cap_.store(false);
    init_query_awaiting_capital_.store(true);

    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_->send(msg, shared_from_this());
}

void trade_server_t::send_init_customer_capital_query()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::CUSTOMERCAPITAL);
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_->send(msg, shared_from_this());
}

bool trade_server_t::prepare_order(place_order_t& order, const uint64_t id, const uint64_t now, std::shared_ptr<receptor_i> receptor)
{
    const ledger_view_t view = ledger_->view(order.contract());
    const order_context_t context{ order, view };
    const decision_t decision = rules_.check(context);

    if (!decision.accept())
    {
        const order_result_t reject = make_reject_result(id, order, decision.reason());
        receptor->recv(msg_t{ msg_t::ORD_STS, const_cast<order_result_t*>(&reject) });
        return false;
    }

    order.set_direction(decision.direction());

    order_result_op_t init_result;
    init_result.init(order, id, now);
    ledger_->place(id, decision, order, init_result, ledger_->owner_id(receptor));

    router_->add(id, receptor);
    return true;
}

void trade_server_t::send(msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (msg.type == msg_t::ABT_ORD)
    {
        const auto& cancel = *static_cast<cancel_order_t*>(msg.buf);
        uint64_t td_id = 0;
        if (!ledger_->rget(cancel.local_id(), td_id))
        {
            order_result_t reject;
            reject.set_local_id(cancel.local_id());
            reject.set_exchange_id(cancel.exchange_id());
            reject.set_contract("");
            reject.set_target_px(0.0);
            reject.set_target_vo(0);
            reject.set_remain_volume(0);
            reject.set_filled_volume(0);
            reject.set_cancel_volume(0);
            reject.set_status(order_result_t::REJECT);
            reject.set_done(true);
            reject.set_direction(place_order_t::OPEN);
            reject.set_time_condition(place_order_t::IOC);
            receptor->recv(msg_t{ msg_t::ORD_STS, &reject });
            return;
        }

        cancel_order_t mapped = cancel;
        mapped.set_local_id(td_id);
        msg_t out = { msg_t::ABT_ORD, &mapped };
        td_->send(out, shared_from_this());
        return;
    }

    if (msg.type == msg_t::EXT_ABT)
    {
        td_->send(msg, receptor);
        return;
    }

    if (msg.type == msg_t::QUE_ORD)
    {
        td_->send(msg, receptor);
        return;
    }

    if (msg.type != msg_t::PLC_ORD && msg.type != msg_t::BAT_PLC_ORD)
    {
        return;
    }

    const auto now = calendar_time_t::local_time().nano_since_epoch();
    const bool is_batch = msg.type == msg_t::BAT_PLC_ORD;
    batch_place_order_t* batch = is_batch ? static_cast<batch_place_order_t*>(msg.buf) : nullptr;
    const int count = is_batch ? static_cast<int>(batch->order_list_size()) : 1;

    std::deque<uint64_t> pending_ids;
    int accepted = 0;

    for (int i = 0; i < count; ++i)
    {
        place_order_t* order_ptr = nullptr;
        if (is_batch)
        {
            order_ptr = batch->mutable_order_list(i);
        }
        else
        {
            order_ptr = static_cast<place_order_t*>(msg.buf);
        }
        place_order_t& order = *order_ptr;
        const uint64_t id = now + static_cast<uint64_t>(i);
        if (!prepare_order(order, id, now, receptor))
        {
            continue;
        }

        pending_ids.push_back(id);
        ++accepted;
    }

    if (accepted == 0)
    {
        return;
    }

    if (is_batch)
    {
        int target = 0;
        for (int i = 0; i < count; ++i)
        {
            if (ledger_->has_tracked_order(now + static_cast<uint64_t>(i)))
            {
                if (target != i)
                {
                    batch->mutable_order_list(target)->CopyFrom(batch->order_list(i));
                }
                ++target;
            }
        }

        while (batch->order_list_size() > target)
        {
            batch->mutable_order_list()->RemoveLast();
        }
        batch->set_order_count(target);
        push_pending_batch(std::move(pending_ids));
    }
    else
    {
        push_pending_single(pending_ids.front());
    }

    td_->send(msg, shared_from_this());
    pop_pending();
}

strategy_position_state_t trade_server_t::strategy_position(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (!receptor)
    {
        return strategy_position_state_t{};
    }
    return ledger_->strategy_position(ledger_->owner_id(receptor), contract);
}

int64_t trade_server_t::strategy_inflight_volume(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (!receptor)
    {
        return 0;
    }
    return ledger_->strategy_inflight_volume(ledger_->owner_id(receptor), contract);
}

void trade_server_t::recv(const msg_t& msg)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (msg.type == msg_t::ORD_STS)
    {
        const auto& from_result = *static_cast<const order_result_t*>(msg.buf);
        const uint64_t from_id = from_result.local_id();

        if (from_result.status() == order_result_t::NEW)
        {
            uint64_t strategy_id = 0;
            if (!consume_pending_new_id(strategy_id))
            {
                PLOUTUS_LOGW("{} NEW td_local_id={} no pending strategy id", _LOG, from_id);
                return;
            }
            ledger_->map_id(from_id, strategy_id);
            return;
        }

        const uint64_t strategy_id = ledger_->translate(from_id);
        if (strategy_id == 0)
        {
            PLOUTUS_LOGW("{} unknown td_local_id={}", _LOG, from_id);
            return;
        }

        const order_result_t previous = ledger_->result_for(strategy_id);
        order_result_t result = from_result;
        result.set_local_id(strategy_id);
        if (!result.has_avg_filled_px() && previous.has_avg_filled_px())
        {
            result.set_avg_filled_px(previous.avg_filled_px());
        }

        if (!ledger_->apply(strategy_id, result))
        {
            PLOUTUS_LOGW("{} inconsistent cumulative order result strategy_id={}", _LOG, strategy_id);
            return;
        }
        router_->route(result);
        if (result.done())
        {
            ledger_->clean(from_id);
        }
        return;
    }

    if (msg.type == msg_t::POS_STS)
    {
        if (query_pos_.load())
        {
            return;
        }
        const auto& position = *static_cast<const query_position_t*>(msg.buf);
        if (position.has_succeed() && !position.succeed())
        {
            if (init_query_awaiting_capital_.exchange(false))
            {
                send_init_customer_capital_query();
            }
            return;
        }
        query_pos_.store(true);
        ledger_->on_position(position);
        if (init_query_awaiting_capital_.exchange(false))
        {
            send_init_customer_capital_query();
        }
        return;
    }

    if (msg.type == msg_t::CUSCAP_STS)
    {
        if (query_cap_.load())
        {
            return;
        }
        const auto& capital = *static_cast<const query_customercapital_t*>(msg.buf);
        if (capital.has_succeed() && !capital.succeed())
        {
            return;
        }
        query_cap_.store(true);
        ledger_->on_capital(capital);
        return;
    }

    PLOUTUS_LOGW("{} unexpected msg type={}", _LOG, msg.type);
}

void trade_server_t::reload_config()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    ledger_->reload_config();
}

void trade_server_t::reload_position()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    ledger_->reload_position();
    query_pos_.store(false);
    query_cap_.store(false);
}

void trade_server_t::reset_margin(const long diff)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    ledger_->reset_margin(diff);
}

void trade_server_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    ledger_->update_price_limits(contract, max_price, min_price);
}

void trade_server_t::print_positions(const std::string& contract)
{
    (void)contract;
}
