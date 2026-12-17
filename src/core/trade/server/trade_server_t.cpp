/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.cpp — Ts 编排层实现（Actor / 单写者）：运行时、下单撤单、回报处理。
 * 启动快照查询见 trade_server_snapshot.cpp，订单流水与重启接管见 trade_server_recovery.cpp，
 * 反手拆单见 trade_server_split.cpp，结果未知订单的核对见 trade_server_reconcile.cpp。
 * 并发契约（路线 A）：所有 public 入口 post 命令到 actor_t 即返回；
 * 唯一工作线程串行执行「view → check → place → add → td_adapter_->send」与
 * 「apply → route → clean」，并在该线程内同步回调策略 receptor。
 * 因此无业务锁、无锁内回调、无 ABBA：策略在 recv 里再 send 只是再 post 一条命令。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_ops.h"
#include "ploutus/interface/order_owner_name_i.h"
#include "ploutus/interface/td_session_source_i.h"
#include "ploutus/interface/external_order_source_i.h"

#include <atomic>
#include <utility>
#include <stdexcept>
#include <algorithm>
#include <exception>

using namespace ploutus::trade;
using namespace ploutus::protobuf;
using namespace ploutus::trade::detail;
using ploutus::i::receptor_i;
using ploutus::time::calendar_time_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::price_limit_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::init_order_result;
using ploutus::protobuf::query_placeorder_t;
using ploutus::protobuf::batch_place_order_t;
using ploutus::protobuf::query_customercapital_t;

namespace
{
    // Ts 单号：进程内唯一；打开订单流水后从流水中最大值之后继续，重启不重号
    std::atomic<uint64_t> g_order_sequence{1};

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
        if (order.has_logical_id()) result.set_logical_id(order.logical_id());
        return result;
    }

    // 保证金估不出来（无穷大）时说明原因；顺序同 estimate_margin / contract_margin_cost 的判断
    const char* margin_hint(const ledger_view_t& view, const double margin)
    {
        if (std::isfinite(margin)) return "";

        if (!view.pos.long_margin_known || !view.pos.short_margin_known)
        {
            return " hint=position margin unknown on this contract: risk.conf positions do not match CTP (see [order_ledger] lines at startup)";
        }

        if (view.margin_rate < 0.0) return " hint=no margin rate for this contract in risk.conf";

        if (!std::isfinite(view.total_margin_cost)) return " hint=position margin unknown on another contract (see [order_ledger] lines at startup)";
        return " hint=margin not computable";
    }

    // 拆单各段，打日志用：方向:手数，逗号分隔
    std::string describe_legs(const std::vector<order_leg_t>& legs)
    {
        if (legs.empty()) return "none";

        std::string text;
        for (const auto& leg : legs)
        {
            text += (text.empty() ? "" : ",") + place_order_t::direction_t_Name(leg.direction) + ":" + std::to_string(leg.volume);
        }
        return text;
    }

    // Ts 准入拒单：打出原因名称和判断用到的账本数字，不必再去翻代码；suppressed 是限频压掉的同类拒单条数
    void log_reject(const std::string& tag, const place_order_t& order, const ledger_view_t& view, const decision_t& decision,
                    const order_result_t::reject_reason_t reason, const uint64_t suppressed)
    {
        const position_snapshot_t& pos = view.pos;
        // 拆单时保证金只算开仓那一段
        const int64_t opening = decision.legs().empty() ? order.volume() : decision.open_volume(order.volume());
        const double margin = estimate_margin(view, order.price(), opening);
        PLOUTUS_LOGW("{} order rejected reason={} contract={} volume={} price={} direction={} legs={} "
            "margin_estimate={:.2f} margin_budget={:.2f} total_margin_cost={:.2f} margin_rate={} "
            "position long_yd/td={}/{} short_yd/td={}/{} long_margin_known={} short_margin_known={} "
            "max_size={} max_net_size={} price_limit={}-{} suppressed={}{}",
            tag, order_result_t::reject_reason_t_Name(reason), order.contract(), order.volume(), order.price(),
            place_order_t::direction_t_Name(decision.direction()), describe_legs(decision.legs()),
            margin, view.margin_budget, view.total_margin_cost, view.margin_rate,
            pos.bought_yesterday, pos.bought, pos.shorten_yesterday, pos.shorten,
            pos.long_margin_known, pos.short_margin_known,
            view.max_size, view.max_net_size, view.min_price, view.max_price, suppressed,
            reason == order_result_t::EXCEED_MARGIN ? margin_hint(view, margin) : "");
    }
} // namespace

uint64_t ploutus::trade::detail::next_order_id()
{
    return g_order_sequence.fetch_add(1, std::memory_order_relaxed);
}

void ploutus::trade::detail::seed_order_ids(const uint64_t next)
{
    auto current = g_order_sequence.load(std::memory_order_relaxed);
    while (current < next && !g_order_sequence.compare_exchange_weak(current, next, std::memory_order_relaxed))
    {
    }
}

std::shared_ptr<receptor_i> ploutus::trade::detail::order_owner(const std::shared_ptr<receptor_i>& receptor)
{
    const auto* forwarded = dynamic_cast<const order_owner_receptor_i*>(receptor.get());
    return forwarded ? forwarded->order_owner() : receptor;
}

trade_server_t::trade_server_t(std::shared_ptr<i::sender_i> td, risk_config_source_t risk_config, const bool allow_close_today, const std::string& account_name)
  : tag_(ploutus::log::instance_tag("trade_server", account_name)), td_adapter_(std::move(td)),
    risk_config_source_(std::move(risk_config)), allow_close_today_(allow_close_today)
{
    if (!account_name.empty())
    {
        alert_source_ = "ts:" + account_name;
        alert_source_set_ = true;
    }

    order_refs_ = dynamic_cast<i::order_ref_source_i*>(td_adapter_.get());
    const risk_config_t config = risk_config_source_();
    ledger_ = std::make_shared<order_ledger_t>(allow_close_today_, config, account_name);
    guard_.set_log_name(account_name);
    guard_.reload(config);
    router_ = std::make_shared<order_router_t>();

    rules_.add(std::make_unique<price_limit_rule_t>());
    rules_.add(std::make_unique<direction_rule_t>());
    rules_.add(std::make_unique<max_size_rule_t>());
    rules_.add(std::make_unique<margin_rule_t>());
    rules_.add(std::make_unique<self_trade_rule_t>());
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server(std::shared_ptr<i::sender_i> td, const bool allow_close_today,
                                                                 const std::string& account_name)
{
    return new_trade_server_with_config(std::move(td), &risk_config_t::from_conf, allow_close_today, account_name);
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server_with_config(std::shared_ptr<i::sender_i> td,
                                                                             risk_config_source_t risk_config,
                                                                             const bool allow_close_today,
                                                                             const std::string& account_name)
{
    // 公开句柄的最后一个持有者触发关停。线程单独持有运行对象，直到已入队的工作执行完毕。
    auto runtime = std::shared_ptr<trade_server_t>(new trade_server_t(std::move(td), std::move(risk_config), allow_close_today,
        account_name));
    auto self = std::shared_ptr<trade_server_t>(runtime.get(), [runtime](trade_server_t*) mutable
    {
        runtime->stop();
        runtime.reset();
    });
    runtime->self_weak_ = self;
    const std::string& tag = runtime->tag_;
    runtime->snapshot_receptor_ = std::make_shared<td_receptor_t>(self, td_receptor_t::role_t::snapshot);
    runtime->adopted_cancel_receptor_ = std::make_shared<td_receptor_t>(self, td_receptor_t::role_t::adopted_cancel);
    if (auto* source = dynamic_cast<i::external_order_source_i*>(runtime->td_adapter_.get()))
    {
        source->set_external_order_receptor(runtime->snapshot_receptor_);
    }
    else
    {
        PLOUTUS_LOGW("{} Td does not report external orders, self-trade check only sees orders of this Ts", tag);
    }

    if (auto* source = dynamic_cast<i::td_session_source_i*>(runtime->td_adapter_.get()))
    {
        // 柜台已登录的会立即推一次当前状态；工作线程还没起，先排在 mailbox 里
        source->set_session_receptor(runtime->snapshot_receptor_);
    }
    else
    {
        PLOUTUS_LOGI("{} Td does not report session state, treated as logged in", tag);
    }
    runtime->actor_.start(runtime);
    return self;
}

trade_server_t::~trade_server_t() = default;

void trade_server_t::stop()
{
    actor_.stop();
}

void trade_server_t::shutdown()
{
    if (actor_.on_worker()) throw std::logic_error("trade_server_t::shutdown must not be called from the Ts worker thread");
    PLOUTUS_LOGI("{} shutdown: draining queued commands", tag_);
    actor_.stop();
    PLOUTUS_LOGI("{} shutdown: worker joined", tag_);
}

bool trade_server_t::post(std::function<void()> job)
{
    return actor_.post(std::move(job));
}

void trade_server_t::wait_idle()
{
    actor_.wait_idle();
}


void trade_server_t::send(msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    // 拷贝载荷：mailbox 异步执行，不能引用调用方栈上的 protobuf。
    switch (msg.type)
    {
        case msg_t::PLC_ORD:
            submit_order(*static_cast<const place_order_t*>(msg.buf), std::move(receptor));
            break;

        case msg_t::BAT_PLC_ORD:
        {
            auto batch = std::make_shared<batch_place_order_t>(*static_cast<batch_place_order_t*>(msg.buf));
            post([this, batch, receptor]
            {
                for (auto& order : *batch->mutable_order_list())
                {
                    place_order(next_order_id(), order, receptor);
                }
            });
            break;
        }

        case msg_t::ABT_ORD:
        case msg_t::EXT_ABT:
        {
            const bool external = msg.type == msg_t::EXT_ABT;
            auto cancel = std::make_shared<cancel_order_t>(*static_cast<cancel_order_t*>(msg.buf));
            post([this, cancel, receptor, external] { handle_cancel_request(*cancel, receptor, external); });
            break;
        }

        case msg_t::QUE_ORD:
        {
            auto query = std::make_shared<query_order_t>(*static_cast<query_order_t*>(msg.buf));
            post([this, query, receptor] { forward_query(*query, receptor); });
            break;
        }

        case msg_t::PRC_LMT:
        {
            // 策略只在涨跌停变化时发，和随后的 PLC_ORD 同一线程入队，先于那笔单生效
            const auto& limit = *static_cast<const price_limit_t*>(msg.buf);
            update_price_limits(limit.contract(), limit.max_price(), limit.min_price());
            break;
        }

        default:
            PLOUTUS_LOGW("{} send: unexpected msg type={}", tag_, msg.type);
            break;
    }
}

void trade_server_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ORD_STS:
            PLOUTUS_LOGW("{} ignored order report without its submission receptor", tag_);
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
        case msg_t::PLCORD_STS:
        {
            auto report = std::make_shared<query_placeorder_t>(*static_cast<const query_placeorder_t*>(msg.buf));
            post([this, report] { on_open_orders_report(*report); });
            break;
        }
        case msg_t::TD_SESSION:
        {
            auto report = std::make_shared<td_session_t>(*static_cast<const td_session_t*>(msg.buf));
            post([this, report] { on_session_report(*report); });
            break;
        }
        default:
            PLOUTUS_LOGW("{} unexpected msg type={}", tag_, msg.type);
            break;
    }
}

uint64_t trade_server_t::submit_order(const place_order_t& order, std::shared_ptr<receptor_i> receptor)
{
    if (!receptor) return 0;

    const auto ts_id = next_order_id();
    auto request = std::make_shared<place_order_t>(order);
    const bool queued = post([this, ts_id, request, receptor = std::move(receptor)]
    {
        place_order(ts_id, *request, receptor);
    });
    if (!queued)
    {
        PLOUTUS_LOGE("{} order dropped after shutdown contract={} volume={} price={}", tag_, order.contract(), order.volume(), order.price());
        return 0;
    }
    return ts_id;
}

void trade_server_t::post_order_report(uint64_t ts_id, const order_result_t& report)
{
    auto copy = std::make_shared<order_result_t>(report);
    post([this, ts_id, copy] { handle_order_report(ts_id, *copy); });
}

void trade_server_t::reload_config()
{
    post([this] { apply_risk_config(risk_config_source_()); });
}

void trade_server_t::reload_config(const risk_config_t& config)
{
    post([this, config] { apply_risk_config(config); });
}

void trade_server_t::apply_risk_config(const risk_config_t& config)
{
    guard_.reload(config);
    ledger_->reload_config(config);
    schedule_capital_check();
    schedule_position_check(true);
}

void trade_server_t::reload_position()
{
    post([this]
    {
        ledger_->reload_position(risk_config_source_());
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

void trade_server_t::log_position(const std::string& contract)
{
    post([this, contract]
    {
        const auto view = ledger_->view(contract);
        const auto& pos = view.pos;
        PLOUTUS_LOGI("{} position contract={} long_yd={} short_yd={} long_td={} short_td={} "
            "buying={} shorting={} selling_yd={} covering_yd={} selling_td={} covering_td={} "
            "margin_cost={} total_margin_cost={} margin_budget={}", tag_, contract,
            pos.bought_yesterday, pos.shorten_yesterday, pos.bought, pos.shorten,
            pos.buying, pos.shorting, pos.selling_yesterday, pos.covering_yesterday, pos.selling, pos.covering,
            pos.margin_cost, view.total_margin_cost, view.margin_budget);
    });
}

strategy_position_state_t trade_server_t::strategy_position(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    return call_on_worker([this, contract, receptor]
    {
        return receptor ? ledger_->strategy_position(ledger_->owner_id(receptor), contract) : strategy_position_state_t{};
    });
}

int64_t trade_server_t::strategy_inflight_volume(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    return call_on_worker([this, contract, receptor]
    {
        return receptor ? ledger_->strategy_inflight_volume(ledger_->owner_id(receptor), contract) : int64_t{0};
    });
}

bool trade_server_t::has_receptor_for_test(const uint64_t id)
{
    return call_on_worker([this, id] { return router_->has_receptor_for_test(id); });
}

void trade_server_t::place_order(uint64_t ts_id, place_order_t& order,
                                        const std::shared_ptr<receptor_i>& receptor)
{
    const auto submitted_at = calendar_time_t::local_time().nano_since_epoch();
    const auto owner = order_owner(receptor);
    if (!owner) return;

    remember_session_listener(receptor);
    const auto decision = admit_order(order, ts_id, receptor);
    if (!decision) return;

    if (!decision->legs().empty())
    {
        place_split_order(ts_id, order, *decision, submitted_at, receptor, owner);
        return;
    }

    order.set_direction(decision->direction());
    auto& context = track_order(ts_id, order, *decision, submitted_at, owner);
    router_->add(ts_id, receptor);
    msg_t request = { msg_t::PLC_ORD, &order };
    send_to_td(ts_id, request, context);
}

trade_server_t::order_state_t& trade_server_t::track_order(const uint64_t id, place_order_t& order, const decision_t& decision,
                                                           const uint64_t now, const std::shared_ptr<receptor_i>& owner)
{
    order_result_t init_result;
    init_order_result(init_result, order, id, now);
    ledger_->place(id, decision, order, init_result, ledger_->owner_id(owner));

    order_state_t fresh;
    // 先取柜台单号再记流水：单号和会话跟下单写在同一行、落盘一次，Td 的 NEW 回报到了不用再补一行 bind 落盘
    uint64_t td_id = 0;
    if (order_refs_ && order_refs_->reserve_order_ref(td_id, reserved_session_) && ledger_->bind_ids(td_id, id))
    {
        order.set_td_ref(td_id);
        fresh.broker_session = reserved_session_;
        fresh.journal_bound = true;
        fresh.journal_session_bound = true;
    }
    else
    {
        // 策略带来的 td_ref 不算数，没取到号就由 Td 自己分配
        order.clear_td_ref();
        td_id = 0;
    }
    journal_place(id, order, owner, td_id, fresh.broker_session);
    guard_.count_order(order.contract());

    fresh.receptor = std::make_shared<td_receptor_t>(self_weak_, td_receptor_t::role_t::order, id);
    fresh.owner = owner;
    return orders_.add(id, std::move(fresh));
}

void trade_server_t::send_to_td(uint64_t ts_id, msg_t& request, const order_state_t& context)
{
    try
    {
        td_adapter_->send(request, context.receptor);
        return;
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("{} Td request outcome unknown ts_id={} type={} error={}", tag_, ts_id, request.type, error.what());
        alert(monitor::severity_t::warning, "request_outcome_unknown", fmt::format("Td request outcome unknown, reconcile by query "
            "ts_id={} type={} error={}", ts_id, static_cast<int>(request.type), error.what()));
    }
    catch (...)
    {
        PLOUTUS_LOGE("{} Td request outcome unknown ts_id={} type={}", tag_, ts_id, request.type);
        alert(monitor::severity_t::warning, "request_outcome_unknown", fmt::format("Td request outcome unknown, reconcile by query "
            "ts_id={} type={}", ts_id, static_cast<int>(request.type)));
    }
    orders_.mark_pending(ts_id, request.type == msg_t::PLC_ORD ? pending_request_t::place : pending_request_t::cancel);
    arm_reconciliation(std::max(std::chrono::steady_clock::now(), next_reconciliation_));
}

/* 提交外部撤单。结果未知时保留原状态并告警。 */
void trade_server_t::send_external_cancel_to_td(cancel_order_t& cancel, const std::shared_ptr<receptor_i>& receptor)
{
    msg_t request{ msg_t::EXT_ABT, &cancel };

    try
    {
        td_adapter_->send(request, receptor);
        return;
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("{} external cancel outcome unknown exch_id={} error={}", tag_, cancel.exchange_id(), error.what());
    }
    catch (...)
    {
        PLOUTUS_LOGE("{} external cancel outcome unknown exch_id={}", tag_, cancel.exchange_id());
    }

    alert(monitor::severity_t::warning, "request_outcome_unknown", 
        fmt::format("External cancel outcome unknown, verify order exch_id={}", cancel.exchange_id()));
}

void trade_server_t::handle_cancel_request(cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor, const bool external)
{
    if (external)
    {
        send_external_cancel_to_td(cancel, receptor);
        return;
    }

    if (!receptor) return;

    const auto owner = order_owner(receptor);
    const auto* const split = orders_.find_split(cancel.local_id());
    if (split != nullptr && split->owned_by(owner))
    {
        cancel_split_order(*split, cancel);
        return;
    }

    auto* const order = orders_.find(cancel.local_id());
    if (order == nullptr || !owner || order->owner.lock() != owner)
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

    // 撤单在途的不重复发；柜台还没给撤单所需编号的先挂起，等 ACCEPT 到了再撤
    if (order_manager_t::prepare_cancel(*order, cancel) == order_manager_t::cancel_step_t::send) send_cancel(cancel.local_id(), cancel, *order);
}

void trade_server_t::send_cancel(uint64_t ts_id, const cancel_order_t& cancel, order_state_t& context)
{
    if (adopted_orders_.count(ts_id))
    {
        cancel_adopted_order(ts_id, context);
        return;
    }

    uint64_t td_id = 0;
    if (!ledger_->find_td_id(ts_id, td_id))
    {
        PLOUTUS_LOGW("{} missing Td order id for cancel ts_id={}", tag_, ts_id);
        return;
    }

    cancel_order_t mapped = cancel;
    mapped.set_local_id(td_id);
    const auto latest = ledger_->order_result(ts_id);
    if (!latest.exchange_id().empty()) mapped.set_exchange_id(latest.exchange_id());

    context.cancel_in_flight = true;
    note_cancel_sent(ts_id, latest.contract());
    msg_t request = { msg_t::ABT_ORD, &mapped };
    send_to_td(ts_id, request, context);
}

void trade_server_t::forward_query(query_order_t& query, std::shared_ptr<receptor_i> receptor)
{
    msg_t out = { msg_t::QUE_ORD, &query };
    td_adapter_->send(out, receptor);
}

void trade_server_t::handle_order_report(uint64_t ts_id, const order_result_t& td_report)
{
    auto* const order = orders_.find(ts_id);
    if (order == nullptr)
    {
        PLOUTUS_LOGW("{} report has no active order ts_id={} td_id={}", tag_, ts_id, td_report.local_id());
        return;
    }

    // 接管的旧单不进 Td 单号映射：新会话的 OrderRef 可能与旧会话重号
    const bool adopted = adopted_orders_.count(ts_id) != 0;
    if (!adopted && td_report.has_local_id())
    {
        if (!ledger_->bind_ids(td_report.local_id(), ts_id))
        {
            PLOUTUS_LOGW("{} conflicting order ids ts_id={} td_id={}", tag_, ts_id, td_report.local_id());
            return;
        }
    }
    else if (!adopted && (td_report.status() != order_result_t::REJECT || !td_report.done()))
    {
        PLOUTUS_LOGW("{} report missing Td order id ts_id={}", tag_, ts_id);
        return;
    }

    if (!td_report.broker_session().empty())
    {
        auto& session = order->broker_session;
        if (!session.empty() && session != td_report.broker_session()) return;
        session = td_report.broker_session();
    }

    auto& bound = *order;
    if (journal_ && td_report.has_local_id()
        && (!bound.journal_bound || (!bound.journal_session_bound && !bound.broker_session.empty())))
    {
        // 会话可能晚于 Td 单号到达（NEW 不带会话），到达后补记一行
        bound.journal_bound = true;
        bound.journal_session_bound = !bound.broker_session.empty();
        journal_->record_bind(ts_id, td_report.local_id(), bound.broker_session);
    }

    if (td_report.status() == order_result_t::NEW && !td_report.done()) return;

    if (!apply_order_report(ts_id, bound, td_report)) on_rejected_report(ts_id, td_report);
}

bool trade_server_t::apply_order_report(const uint64_t ts_id, order_state_t& order, const order_result_t& td_report)
{
    const auto result = ledger_->apply_report(ts_id, td_report);
    if (!result) return false;

    if (journal_) journal_->record_report(ts_id, *result);

    orders_.settle_request(ts_id, *result);

    if (result->done())
    {
        // 真正结单才离开订单表和待核对表
        ledger_->remove_order(ts_id);
        const uint64_t parent_id = orders_.complete(ts_id);   // order 引用随之失效，下面不再使用
        deliver_report(ts_id, parent_id, *result);
        return true;
    }

    const uint64_t parent_id = order.parent_id;
    if (auto cancel = order_manager_t::on_live_report(order, td_report.cancel_ready(), result->status())) send_cancel(ts_id, *cancel, order);
    deliver_report(ts_id, parent_id, *result);
    return true;
}

std::optional<decision_t> trade_server_t::admit_order(const place_order_t& order, const uint64_t id,
                                                      const std::shared_ptr<receptor_i>& receptor)
{
    const ledger_view_t view = ledger_->view(order.contract());
    const order_context_t context{ order, view };
    const decision_t decision = rules_.check(context);

    auto reason = decision.reason();
    if (decision.accept() && td_state_ != td_session_t::LOGGED_IN)
    {
        reason = order_result_t::TD_DISCONNECTED;
    }
    else if (decision.accept())
    {
        // 规则链通过后再过账户级关卡：停止交易只放行纯平仓，报单 / 撤单笔数按要发往柜台的笔数算
        const bool opens = decision.open_volume(order.volume()) != 0;
        const std::size_t exchange_orders = decision.legs().empty() ? 1 : decision.legs().size();
        reason = guard_.check(order.contract(), opens, exchange_orders);
        if (reason == order_result_t::NO_ERROR && awaiting_position_snapshot_ && opens) reason = order_result_t::POSITION_NOT_READY;
    }

    if (reason != order_result_t::NO_ERROR)
    {
        // 策略被拒后常在下一个 tick 重发同样的单：同一合约同一原因 10 秒内只打一条
        uint64_t suppressed = 0;
        if (reject_logs_.allow({ order.contract(), static_cast<int>(reason) }, std::chrono::steady_clock::now(), suppressed))
        {
            if (reason == order_result_t::TD_DISCONNECTED)
            {
                PLOUTUS_LOGW("{} order rejected, Td not logged in contract={} volume={} price={} td_state={} suppressed={}", tag_,
                    order.contract(), order.volume(), order.price(), td_session_t::state_t_Name(td_state_), suppressed);
            }
            else if (decision.accept() && reason != order_result_t::POSITION_NOT_READY)
            {
                const auto used = guard_.counters(order.contract());
                PLOUTUS_LOGW("{} order rejected by account guard reason={} contract={} volume={} price={} legs={} "
                    "orders={} cancels={} halt_reason={} suppressed={}",
                    tag_, order_result_t::reject_reason_t_Name(reason), order.contract(), order.volume(), order.price(),
                    describe_legs(decision.legs()), used.orders, used.cancels, guard_.halt_reason(), suppressed);
            }
            else
            {
                log_reject(tag_, order, view, decision, reason, suppressed);
            }
        }
        const order_result_t reject = make_reject_result(id, order, reason);
        receptor->recv(msg_t{ msg_t::ORD_STS, const_cast<order_result_t*>(&reject) });
        return std::nullopt;
    }
    return decision;
}
