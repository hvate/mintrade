/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.cpp — Ts 编排层实现（Actor / 单写者）。
 * 并发契约（路线 A）：所有 public 入口 post 命令到 mailbox 即返回；
 * 唯一工作线程 run() 串行执行「view → check → place → add → td_adapter_->send」与
 * 「apply → route → clean」，并在该线程内同步回调策略 receptor。
 * 因此无业务锁、无锁内回调、无 ABBA：策略在 recv 里再 send 只是再 post 一条命令。
 */
#include "trade_server_t.h"

#include "ploutus/interface/order_recovery_i.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_op_t.h"

#include <atomic>
#include <exception>
#include <stdexcept>
#include <utility>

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

    uint64_t next_order_id()
    {
        static std::atomic<uint64_t> sequence{1};
        return sequence.fetch_add(1, std::memory_order_relaxed);
    }

    std::shared_ptr<receptor_i> order_owner(const std::shared_ptr<receptor_i>& receptor)
    {
        const auto* forwarded = dynamic_cast<const order_owner_receptor_i*>(receptor.get());
        return forwarded ? forwarded->order_owner() : receptor;
    }

    order_result_t make_reject_result(const uint64_t id, const place_order_t& order, const order_result_t::reject_reason_t reason)
    {
        order_result_t result;
        result.set_local_id(id);
        result.set_status(order_result_t::REJECT);
        result.set_reason(reason);
        result.set_done(true);
        result.set_contract(order.contract());
        result.set_exchange_id("");
        result.set_target_px(order.price());
        result.set_target_vo(order.volume());
        result.set_remain_volume(0);
        result.set_filled_volume(0);
        result.set_cancel_volume(0);
        result.set_direction(order.direction());
        result.set_time_condition(order.time_condition());
        return result;
    }
} // namespace

class trade_server_t::td_order_receptor_t final : public receptor_i
{
    public:
        td_order_receptor_t(std::weak_ptr<trade_server_t> server, uint64_t order_id)
          : server_(std::move(server)), order_id_(order_id)
        {
        }

        void recv(const msg_t& message) override
        {
            if (auto server = server_.lock())
            {
                if (order_id_ && message.type == msg_t::ORD_STS)
                {
                    server->post_td_order_report(order_id_, *static_cast<const order_result_t*>(message.buf));
                }
                else if (!order_id_ && (message.type == msg_t::POS_STS || message.type == msg_t::CUSCAP_STS))
                {
                    server->recv(message);
                }
            }
        }

    private:
        std::weak_ptr<trade_server_t> server_;
        uint64_t order_id_;
};

trade_server_t::trade_server_t(std::shared_ptr<i::sender_i> td, const bool allow_close_today)
  : td_adapter_(std::move(td)), allow_close_today_(allow_close_today)
{
    ledger_ = std::make_shared<order_ledger_t>(allow_close_today_);
    router_ = std::make_shared<order_router_t>();

    rules_.add(std::make_unique<price_limit_rule_t>());
    rules_.add(std::make_unique<direction_rule_t>());
    rules_.add(std::make_unique<max_size_rule_t>());
    rules_.add(std::make_unique<margin_rule_t>());
    rules_.add(std::make_unique<self_trade_rule_t>());
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server(std::shared_ptr<i::sender_i> td, const bool allow_close_today)
{
    // 公开句柄的最后一个持有者触发关停。线程单独持有运行对象，直到已入队的工作执行完毕。
    auto runtime = std::shared_ptr<trade_server_t>(new trade_server_t(std::move(td), allow_close_today));
    auto self = std::shared_ptr<trade_server_t>(runtime.get(), [runtime](trade_server_t*) mutable
    {
        runtime->stop();
        runtime.reset();
    });
    runtime->self_weak_ = self;
    runtime->snapshot_receptor_ = std::make_shared<td_order_receptor_t>(self, 0);
    runtime->worker_ = std::thread([runtime] { runtime->run(); });
    return self;
}

trade_server_t::~trade_server_t() = default;

void trade_server_t::stop()
{
    {
        std::unique_lock<std::mutex> lock(mailbox_mutex_);
        if (stopping_)
        {
            return;
        }
        stopping_ = true;
    }
    mailbox_cv_.notify_all();
    if (worker_.joinable())
    {
        if (worker_.get_id() == std::this_thread::get_id())
        {
            worker_.detach();
        }
        else
        {
            worker_.join();
        }
    }
}

void trade_server_t::run()
{
    for (;;)
    {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mailbox_mutex_);
            const auto work_ready = [this] { return stopping_ || !mailbox_.empty(); };
            if (pending_requests_.empty())
            {
                mailbox_cv_.wait(lock, work_ready);
            }
            else
            {
                mailbox_cv_.wait_until(lock, next_reconciliation_, work_ready);
            }

            if (!stopping_ && !pending_requests_.empty() && std::chrono::steady_clock::now() >= next_reconciliation_)
            {
                next_reconciliation_ = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                job = [this] { reconcile_next_order(); };
            }
            else if (mailbox_.empty())
            {
                if (stopping_)
                {
                    return;
                }
                continue;
            }
            else
            {
                job = std::move(mailbox_.front());
                mailbox_.pop_front();
            }
            ++active_jobs_;
        }

        try
        {
            job();
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("{} exception in worker command: {}", _LOG, error.what());
        }
        catch (...)
        {
            PLOUTUS_LOGE("{} exception in worker command", _LOG);
        }
        {
            std::lock_guard<std::mutex> lock(mailbox_mutex_);
            --active_jobs_;
        }
        mailbox_cv_.notify_all();
    }
}


bool trade_server_t::post(std::function<void()> job)
{
    {
        std::unique_lock<std::mutex> lock(mailbox_mutex_);
        if (stopping_)
        {
            return false;
        }
        mailbox_.push_back(std::move(job));
    }
    mailbox_cv_.notify_all();
    return true;
}

std::map<uint64_t, trade_server_t::pending_request_t> trade_server_t::pending_requests()
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        return pending_requests_;
    }

    auto promise = std::make_shared<std::promise<std::map<uint64_t, pending_request_t>>>();
    auto result = promise->get_future();
    if (!post([this, promise] { promise->set_value(pending_requests_); }))
    {
        throw std::runtime_error("trade_server_t is stopping");
    }
    return result.get();
}

void trade_server_t::reconcile_next_order()
{
    auto* recovery = dynamic_cast<i::order_recovery_i*>(td_adapter_.get());
    if (!recovery || pending_requests_.empty())
    {
        return;
    }

    auto next = pending_requests_.upper_bound(last_reconciled_id_);
    if (next == pending_requests_.end())
    {
        next = pending_requests_.begin();
    }
    last_reconciled_id_ = next->first;
    uint64_t td_id = 0;
    if (ledger_->find_td_order_id(next->first, td_id))
    {
        const auto& context = td_orders_.at(next->first);
        recovery->reconcile_order(td_id, context.broker_session, ledger_->result_for(next->first).contract(), context.receptor);
    }
}

void trade_server_t::wait_idle()
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        throw std::logic_error("trade_server_t::wait_idle must not be called from the worker thread");
    }

    std::unique_lock<std::mutex> lock(mailbox_mutex_);
    mailbox_cv_.wait(lock, [this]
    {
        return stopping_ || (mailbox_.empty() && active_jobs_ == 0);
    });
}


void trade_server_t::send(msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    // 拷贝载荷：mailbox 异步执行，不能引用调用方栈上的 protobuf。
    if (msg.type == msg_t::PLC_ORD)
    {
        submit_order(*static_cast<const place_order_t*>(msg.buf), std::move(receptor));
    }
    else if (msg.type == msg_t::BAT_PLC_ORD)
    {
        auto batch = std::make_shared<batch_place_order_t>(*static_cast<batch_place_order_t*>(msg.buf));
        post([this, batch, receptor]
        {
            for (auto& order : *batch->mutable_order_list())
            {
                submit_order_to_td(next_order_id(), order, receptor);
            }
        });
    }
    else if (msg.type == msg_t::ABT_ORD)
    {
        auto cancel = std::make_shared<cancel_order_t>(*static_cast<cancel_order_t*>(msg.buf));
        post([this, cancel, receptor] { handle_cancel_request(*cancel, receptor, false); });
    }
    else if (msg.type == msg_t::EXT_ABT)
    {
        auto cancel = std::make_shared<cancel_order_t>(*static_cast<cancel_order_t*>(msg.buf));
        post([this, cancel, receptor] { handle_cancel_request(*cancel, receptor, true); });
    }
    else if (msg.type == msg_t::QUE_ORD)
    {
        auto query = std::make_shared<query_order_t>(*static_cast<query_order_t*>(msg.buf));
        post([this, query, receptor] { forward_query(*query, receptor); });
    }
    else
    {
        PLOUTUS_LOGW("{} send: unexpected msg type={}", _LOG, msg.type);
    }
}

void trade_server_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ORD_STS:
            PLOUTUS_LOGW("{} ignored order report without its submission receptor", _LOG);
            break;
        case msg_t::POS_STS:
        {
            auto report = std::make_shared<query_position_t>(*static_cast<const query_position_t*>(msg.buf));
            post([this, report] { on_position_report(*report); });
            break;
        }
        case msg_t::CUSCAP_STS:
        {
            auto report = std::make_shared<query_customercapital_t>(*static_cast<const query_customercapital_t*>(msg.buf));
            post([this, report] { on_capital_report(*report); });
            break;
        }
        default:
            PLOUTUS_LOGW("{} unexpected msg type={}", _LOG, msg.type);
            break;
    }
}

uint64_t trade_server_t::submit_order(const place_order_t& order, std::shared_ptr<receptor_i> receptor)
{
    if (!receptor)
    {
        return 0;
    }

    const auto order_id = next_order_id();
    auto request = std::make_shared<place_order_t>(order);
    const bool queued = post([this, order_id, request, receptor = std::move(receptor)]
    {
        submit_order_to_td(order_id, *request, receptor);
    });
    return queued ? order_id : 0;
}

void trade_server_t::post_td_order_report(uint64_t order_id, const order_result_t& report)
{
    auto copy = std::make_shared<order_result_t>(report);
    post([this, order_id, copy] { handle_td_order_report(order_id, *copy); });
}

void trade_server_t::init_query()
{
    post([this] { request_initial_position_snapshot(); });
}

void trade_server_t::send_init_customer_capital_query()
{
    post([this] { request_capital_snapshot(); });
}

void trade_server_t::reload_config()
{
    post([this] { ledger_->reload_config(); });
}

void trade_server_t::reload_position()
{
    post([this]
    {
        ledger_->reload_position();
        position_snapshot_applied_ = false;
        capital_snapshot_applied_ = false;
    });
}

void trade_server_t::reset_margin(const long diff)
{
    post([this, diff] { ledger_->reset_margin(diff); });
}

void trade_server_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)
{
    post([this, contract, max_price, min_price] { ledger_->update_price_limits(contract, max_price, min_price); });
}

void trade_server_t::print_positions(const std::string& contract)
{
    (void)contract;
}

strategy_position_state_t trade_server_t::strategy_position(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        return receptor ? ledger_->strategy_position(ledger_->owner_id(receptor), contract) : strategy_position_state_t{};
    }

    auto result = std::make_shared<std::promise<strategy_position_state_t>>();
    auto future = result->get_future();
    if (!post([this, contract, receptor, result]
    {
        if (receptor)
        {
            result->set_value(ledger_->strategy_position(ledger_->owner_id(receptor), contract));
        }
        else
        {
            result->set_value(strategy_position_state_t{});
        }
    }))
    {
        throw std::runtime_error("trade_server_t is stopping");
    }
    return future.get();
}

int64_t trade_server_t::strategy_inflight_volume(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        return receptor ? ledger_->strategy_inflight_volume(ledger_->owner_id(receptor), contract) : 0;
    }

    auto result = std::make_shared<std::promise<int64_t>>();
    auto future = result->get_future();
    if (!post([this, contract, receptor, result]
    {
        if (receptor)
        {
            result->set_value(ledger_->strategy_inflight_volume(ledger_->owner_id(receptor), contract));
        }
        else
        {
            result->set_value(0);
        }
    }))
    {
        throw std::runtime_error("trade_server_t is stopping");
    }
    return future.get();
}

bool trade_server_t::has_receptor_for_test(const uint64_t id)
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        return router_->has_receptor_for_test(id);
    }

    auto result = std::make_shared<std::promise<bool>>();
    auto future = result->get_future();
    if (!post([this, id, result] { result->set_value(router_->has_receptor_for_test(id)); }))
    {
        throw std::runtime_error("trade_server_t is stopping");
    }
    return future.get();
}

void trade_server_t::submit_order_to_td(uint64_t order_id, place_order_t& order,
                                        const std::shared_ptr<receptor_i>& receptor)
{
    const auto submitted_at = calendar_time_t::local_time().nano_since_epoch();
    const auto owner = order_owner(receptor);
    if (!owner || !admit_order(order, order_id, submitted_at, receptor, owner))
    {
        return;
    }

    auto td_receptor = std::make_shared<td_order_receptor_t>(self_weak_, order_id);
    const auto context = td_orders_.emplace(order_id, td_order_context_t{td_receptor, owner, std::nullopt, false, false, {}}).first;
    msg_t request = { msg_t::PLC_ORD, &order };
    send_td_order_request(order_id, request, context->second);
}

void trade_server_t::send_td_order_request(uint64_t order_id, msg_t& request, const td_order_context_t& context)
{
    try
    {
        td_adapter_->send(request, context.receptor);
        return;
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("{} Td request outcome unknown order_id={} type={}: {}", _LOG, order_id, request.type, error.what());
    }
    catch (...)
    {
        PLOUTUS_LOGE("{} Td request outcome unknown order_id={} type={}", _LOG, order_id, request.type);
    }
    pending_requests_[order_id] = request.type == msg_t::PLC_ORD ? pending_request_t::place : pending_request_t::cancel;
}

void trade_server_t::handle_cancel_request(cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor, const bool external)
{
    if (external)
    {
        msg_t out = { msg_t::EXT_ABT, &cancel };
        td_adapter_->send(out, receptor);
        return;
    }

    const auto context = td_orders_.find(cancel.local_id());
    if (!receptor)
    {
        return;
    }

    const auto owner = order_owner(receptor);
    if (context == td_orders_.end() || !owner || context->second.owner.lock() != owner)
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

    if (context->second.cancel_in_flight)
    {
        return;
    }

    if (!context->second.ready_to_cancel)
    {
        context->second.deferred_cancel = cancel;
        return;
    }

    forward_td_cancel(context->first, cancel, context->second);
}

void trade_server_t::forward_td_cancel(uint64_t order_id, const cancel_order_t& cancel, td_order_context_t& context)
{
    uint64_t td_order_id = 0;
    if (!ledger_->find_td_order_id(order_id, td_order_id))
    {
        PLOUTUS_LOGW("{} missing Td order id for cancel order_id={}", _LOG, order_id);
        return;
    }

    cancel_order_t mapped = cancel;
    mapped.set_local_id(td_order_id);
    const auto latest = ledger_->result_for(order_id);
    if (!latest.exchange_id().empty())
    {
        mapped.set_exchange_id(latest.exchange_id());
    }

    context.cancel_in_flight = true;
    msg_t request = { msg_t::ABT_ORD, &mapped };
    send_td_order_request(order_id, request, context);
}

void trade_server_t::forward_query(query_order_t& query, std::shared_ptr<receptor_i> receptor)
{
    msg_t out = { msg_t::QUE_ORD, &query };
    td_adapter_->send(out, receptor);
}

void trade_server_t::handle_td_order_report(uint64_t order_id, const order_result_t& td_report)
{
    const auto context = td_orders_.find(order_id);
    if (context == td_orders_.end())
    {
        PLOUTUS_LOGW("{} report has no active order order_id={} td_order_id={}", _LOG, order_id, td_report.local_id());
        return;
    }

    if (td_report.has_local_id())
    {
        if (!ledger_->try_bind_order_ids(td_report.local_id(), order_id))
        {
            PLOUTUS_LOGW("{} conflicting order ids order_id={} td_order_id={}", _LOG, order_id, td_report.local_id());
            return;
        }
    }
    else if (td_report.status() != order_result_t::REJECT || !td_report.done())
    {
        PLOUTUS_LOGW("{} report missing Td order id order_id={}", _LOG, order_id);
        return;
    }

    if (!td_report.broker_session().empty())
    {
        auto& session = context->second.broker_session;
        if (!session.empty() && session != td_report.broker_session())
        {
            return;
        }
        session = td_report.broker_session();
    }

    if (td_report.status() == order_result_t::NEW && !td_report.done())
    {
        return;
    }

    const auto result = ledger_->apply_report(order_id, td_report);
    if (!result)
    {
        PLOUTUS_LOGW("{} inconsistent cumulative order result order_id={}", _LOG, order_id);
        return;
    }

    const auto pending = pending_requests_.find(order_id);
    if (pending != pending_requests_.end() && (pending->second == pending_request_t::place
        || result->done() || result->status() == order_result_t::CANCEL_REJECTED))
    {
        pending_requests_.erase(pending);
    }

    if (result->done())
    {
        ledger_->remove_completed_strategy_order(order_id);
        td_orders_.erase(context);
        router_->route(*result);
        return;
    }

    auto& order = context->second;
    order.ready_to_cancel = td_report.cancel_ready();
    if (result->status() == order_result_t::CANCEL_REJECTED)
    {
        order.cancel_in_flight = false;
    }

    if (order.ready_to_cancel && order.deferred_cancel)
    {
        auto cancel = std::move(*order.deferred_cancel);
        order.deferred_cancel.reset();
        forward_td_cancel(order_id, cancel, order);
    }
    router_->route(*result);
}

void trade_server_t::on_position_report(const query_position_t& position)
{
    if (position_snapshot_applied_)
    {
        return;
    }

    if (position.has_succeed() && !position.succeed())
    {
        if (query_capital_after_position_)
        {
            query_capital_after_position_ = false;
            request_capital_snapshot();
        }
        return;
    }
    position_snapshot_applied_ = true;
    ledger_->on_position(position);
    awaiting_position_snapshot_ = false;
    if (query_capital_after_position_)
    {
        query_capital_after_position_ = false;
        request_capital_snapshot();
    }
}

void trade_server_t::on_capital_report(const query_customercapital_t& capital)
{
    if (capital_snapshot_applied_)
    {
        return;
    }

    if (capital.has_succeed() && !capital.succeed())
    {
        return;
    }
    capital_snapshot_applied_ = true;
    ledger_->on_capital(capital);
}

void trade_server_t::request_initial_position_snapshot()
{
    position_snapshot_applied_ = false;
    capital_snapshot_applied_ = false;
    awaiting_position_snapshot_ = true;
    query_capital_after_position_ = true;

    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);

    msg_t msg = { msg_t::QUE_ORD, &query };
    td_adapter_->send(msg, snapshot_receptor_);
}

void trade_server_t::request_capital_snapshot()
{
    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::CUSTOMERCAPITAL);

    msg_t msg = { msg_t::QUE_ORD, &query };
    td_adapter_->send(msg, snapshot_receptor_);
}

bool trade_server_t::admit_order(place_order_t& order, const uint64_t id, const uint64_t now,
                                 const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<receptor_i>& owner)
{
    const ledger_view_t view = ledger_->view(order.contract());
    const order_context_t context{ order, view };
    const decision_t decision = rules_.check(context);

    const bool opening_before_snapshot = awaiting_position_snapshot_ && decision.direction() == place_order_t::OPEN;
    if (!decision.accept() || opening_before_snapshot)
    {
        const auto reason = decision.accept() ? order_result_t::EXCEED_MARGIN : decision.reason();
        const order_result_t reject = make_reject_result(id, order, reason);
        receptor->recv(msg_t{ msg_t::ORD_STS, const_cast<order_result_t*>(&reject) });
        return false;
    }

    order.set_direction(decision.direction());

    order_result_op_t init_result;
    init_result.init(order, id, now);
    ledger_->place(id, decision, order, init_result, ledger_->owner_id(owner));

    router_->add(id, receptor);
    return true;
}
