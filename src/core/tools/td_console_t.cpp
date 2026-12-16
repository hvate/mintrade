/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_console_t（Tcon）实现 — 交互式/脚本化交易控制台。
 *
 * 链路（Ss+Td）：add_contract → SUB_SYM（receptor 为 md_tap_t）→ ACK_MKT/PUB_MKT → handler，再 on_market_data。
 * 链路（仅 Td）：place_order / cancel_order / query_order 直接发给 Td。
 * 平仓：QUE_ORD(POSITION) → POS_STS → on_position 登记 → PUB_MKT → losswin place_loss_order。
 */

#include "td_console_t.h"
#include "types/market_data_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/signal/signal_server_t.h"
#include "pricer/strategy/order_handler_t.h"
#include "pricer/strategy/losswin_handler_t.h"
#include "pricer/strategy/position_monitor_t.h"

#include <thread>
#include <cassert>
#include <utility>

using namespace ploutus::console;

using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::signal::signal_server_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;
using ploutus::pricer::strategy::order_handler_t;
using ploutus::pricer::strategy::losswin_handler_t;
using ploutus::pricer::strategy::position_monitor_t;

namespace
{
    const char* const k_log_tag = "[td_console]";

    uint64_t now_nano()
    {
        return calendar_time_t::local_time().nano_since_epoch();
    }

    // 一行持仓的净量（多正空负）。有 position 用它：CTP 的 YdPosition 是昨日静态量，不随今天平仓减少。
    int64_t row_position(const query_position_t::info_t& info)
    {
        return info.has_position() ? info.position() : info.ydposition() + info.todayposition();
    }

    void log_order_result(const order_result_t& result)
    {
        const std::string reason = result.status() == order_result_t::REJECT
            ? " reason=" + order_result_t::reject_reason_t_Name(result.reason()) : std::string();
        PLOUTUS_LOGI("{} {} order <{}>(local) <{}>(exchange) contract={} status={}(done={}) price={:.3f} volume={} "
            "target={} filled={} remain={}{}",
            k_log_tag, std::string(calendar_time_t::from_nano_since_epoch(result.timestamp())),
            result.local_id(), result.exchange_id(), result.contract(),
            order_result_t::status_t_Name(result.status()), result.done(),
            result.price(), result.volume(), result.target_vo(), result.filled_volume(), result.remain_volume(), reason);
    }

    void log_depth(const query_depth_result& result)
    {
        PLOUTUS_LOGI("{} query depth result rows={}", k_log_tag, result.data_size());
        for (const auto& row : result.data())
        {
            PLOUTUS_LOGI("{} contract={} openPrice={} tradingDay={} volume={} openInterest={} lastPrice={} preClose={} "
                "high={} low={} upperLimit={} lowerLimit={}",
                k_log_tag, row.contract(), row.openprice(), row.tradingday(), row.volume(), row.openinterest(),
                row.lastprice(), row.precloseprice(), row.highestprice(), row.lowestprice(),
                row.upperlimitprice(), row.lowerlimitprice());
        }
    }

    void log_commission(const query_commission_result& result)
    {
        PLOUTUS_LOGI("{} commission contract={} succeed={} openRatioByMoney={} openRatioByVolume={} closeRatioByMoney={} "
            "closeRatioByVolume={} closeTodayRatioByMoney={} closeTodayRatioByVolume={}",
            k_log_tag, result.contract(), result.succeed(), result.openratiobymoney(), result.openratiobyvolume(),
            result.closeratiobymoney(), result.closeratiobyvolume(),
            result.closetodayratiobymoney(), result.closetodayratiobyvolume());
    }

    void log_instruments(const query_instrument_result& result)
    {
        PLOUTUS_LOGI("{} query instrument result rows={}", k_log_tag, result.data_size());
        for (const auto& row : result.data())
        {
            PLOUTUS_LOGI("{} contract={} openDate={} expireDate={} startDelivDate={} volumeMultiple={} priceTick={} "
                "longMarginRatio={} shortMarginRatio={}",
                k_log_tag, row.contract(), row.opendate(), row.expiredate(), row.startdelivdate(),
                row.volumemultiple(), row.pricetick(), row.longmarginratio(), row.shortmarginratio());
        }
    }
} // namespace

// 订阅行情时挂在 Ss 上的 receptor：每个合约一个。
// ACK_MKT / PUB_MKT 先交给 handler，再通知控制台，控制台据此下单时 handler 已经处理过这笔行情。
class td_console_t::md_tap_t final : public receptor_i
{
    public:
        md_tap_t(std::weak_ptr<td_console_t> console, std::string contract, std::shared_ptr<receptor_i> handler)
          : console_(std::move(console)),
            contract_(std::move(contract)),
            handler_(std::move(handler))
        {
        }

        virtual void recv(const msg_t& msg) override final
        {
            handler_->recv(msg);
            if (msg.type != msg_t::ACK_MKT && msg.type != msg_t::PUB_MKT) return;

            if (auto console = console_.lock()) console->on_market_data(contract_, msg);
        }

    private:
        const std::weak_ptr<td_console_t> console_;
        const std::string contract_;
        const std::shared_ptr<receptor_i> handler_;
};

td_console_t::td_console_t(std::shared_ptr<signal_server_t> ss, std::shared_ptr<sender_i> td)
  : td_(std::move(td)),
    ss_(std::move(ss))
{
    assert(td_);
}

std::shared_ptr<td_console_t> td_console_t::new_console(std::shared_ptr<sender_i> td)
{
    return std::shared_ptr<td_console_t>(new td_console_t(nullptr, std::move(td)));
}

std::shared_ptr<td_console_t> td_console_t::new_console(std::shared_ptr<signal_server_t> ss, std::shared_ptr<sender_i> td)
{
    assert(ss);
    return std::shared_ptr<td_console_t>(new td_console_t(std::move(ss), std::move(td)));
}

void td_console_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ORD_STS:
            log_order_result(*static_cast<const order_result_t*>(msg.buf));
            return;

        case msg_t::POS_STS:
            on_position(*static_cast<const query_position_t*>(msg.buf));
            return;

        case msg_t::DEPTH_STS:
            log_depth(*static_cast<const query_depth_result*>(msg.buf));
            return;

        case msg_t::COMIS_STS:
            log_commission(*static_cast<const query_commission_result*>(msg.buf));
            return;

        case msg_t::INSTR_STS:
            log_instruments(*static_cast<const query_instrument_result*>(msg.buf));
            return;

        case msg_t::TD_SESSION:
        {
            const auto& session = *static_cast<const ploutus::protobuf::td_session_t*>(msg.buf);
            PLOUTUS_LOGW("{} Td session state={} code={} message={}", k_log_tag,
                ploutus::protobuf::td_session_t::state_t_Name(session.state()), session.code(), session.message());
            return;
        }

        // 行情走 md_tap_t，控制台不订阅因子：这些到了这里也不用处理
        case msg_t::SUB_MKT:
        case msg_t::ACK_MKT:
        case msg_t::PUB_MKT:
        case msg_t::AKU_MKT:
        case msg_t::ACK_SIG:
        case msg_t::PUB_SIG:
        case msg_t::AKU_SIG:
            PLOUTUS_LOGD("{} ignore msg type {}", k_log_tag, static_cast<int>(msg.type));
            return;

        default:
            PLOUTUS_LOGW("{} unexpected msg type {}", k_log_tag, static_cast<int>(msg.type));
            return;
    }
}

void td_console_t::place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int oper)
{
    place_order_t place;
    place.set_timestamp(now_nano());
    place.set_price(price);
    place.set_volume(volume);
    place.set_contract(contract);
    place.set_direction(static_cast<place_order_t::direction_t>(direction));
    place.set_operation_type(static_cast<place_order_t::operation_type_t>(oper));
    place.set_time_condition(static_cast<place_order_t::time_condition_t>(time_condition));

    msg_t msg = { msg_t::PLC_ORD, &place };
    td_->send(msg, shared_from_this());
}

void td_console_t::multithread_place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int thread_num, int oper)
{
    auto self = shared_from_this();
    std::vector<std::thread> threads;
    threads.reserve(thread_num > 0 ? static_cast<size_t>(thread_num) : 0);
    for (int i = 0; i < thread_num; ++i)
    {
        threads.emplace_back([self, contract, price, volume, time_condition, direction, oper]
        {
            self->place_order(contract, price, volume, time_condition, direction, oper);
        });
    }

    for (auto& thread : threads)
    {
        thread.join();
    }
}

void td_console_t::cancel_order(uint64_t local_id, const std::string& exchange_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    td_->send(msg, shared_from_this());
}

void td_console_t::query_order(const std::string& contract, int kind)
{
    if (!query_order_t::type_t_IsValid(kind))
    {
        PLOUTUS_LOGW("{} query_order: unknown kind {}", k_log_tag, kind);
        return;
    }

    query_order_t query;
    query.set_contract(contract);
    query.set_kind(static_cast<query_order_t::type_t>(kind));
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_->send(msg, shared_from_this());
}

void td_console_t::add_contract(const std::string& contract, const std::string& tag, int type)
{
    if (!require_ss("add_contract")) return;

    if (type != LOSSWIN && type != ORDERHAND)
    {
        PLOUTUS_LOGW("{} add_contract {}: unknown type {} (LOSSWIN={} ORDERHAND={})", k_log_tag, contract, type, int(LOSSWIN), int(ORDERHAND));
        return;
    }

    const std::string symbol = symbol_parser_t::get_symbol(contract);
    if (symbol.empty())
    {
        PLOUTUS_LOGW("{} add_contract {}: contract not in symbol_list, not added", k_log_tag, contract);
        return;
    }

    std::shared_ptr<md_tap_t> tap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto existing = contracts_.find(contract);
        if (existing != contracts_.end())
        {
            PLOUTUS_LOGD("{} add_contract {}: already added as {}", k_log_tag, contract, existing->second.losswin ? "LOSSWIN" : "ORDERHAND");
            return;
        }

        contract_t entry;
        entry.order_handler = std::make_shared<order_handler_t>(contract, tag, symbol_parser_t::get_ticksize(contract),
            std::make_shared<position_monitor_t>(contract), td_, nullptr);
        std::shared_ptr<receptor_i> md_receptor = entry.order_handler;
        if (type == LOSSWIN)
        {
            entry.losswin = std::make_shared<losswin_handler_t>(entry.order_handler);
            entry.order_handler->set_chain(entry.losswin, false);
            entry.losswin->set_chain(shared_from_this());
            md_receptor = entry.losswin;
        }

        entry.tap = std::make_shared<md_tap_t>(weak_from_this(), contract, md_receptor);
        tap = entry.tap;
        contracts_.emplace(contract, std::move(entry));
    }

    PLOUTUS_LOGI("{} add_contract {} symbol={} tag={} type={}", k_log_tag, contract, symbol, tag, type == LOSSWIN ? "LOSSWIN" : "ORDERHAND");
    // 放锁后订阅：Ss 可能在 send 里同步回 ACK_MKT，经 tap 进 on_market_data
    subscription_t subscription;
    subscription.set_name(symbol);
    subscription.set_is_local(true);
    msg_t msg = { msg_t::SUB_SYM, &subscription };
    ss_->send(msg, tap);
}

void td_console_t::smart_limit_order(const std::string& contract, int64_t volume)
{
    route_t route;
    if (find_route(contract, "smart_limit_order", false, md_need_t::BOOK, volume, route)) route.order_handler->smart_limit_order(now_nano(), volume);
}

void td_console_t::smart_market_order(const std::string& contract, int64_t volume)
{
    route_t route;
    if (find_route(contract, "smart_market_order", false, md_need_t::BOOK, volume, route)) route.order_handler->smart_market_order(now_nano(), volume);
}

void td_console_t::aggressive_limit_order(const std::string& contract, int64_t volume)
{
    route_t route;
    if (find_route(contract, "aggressive_limit_order", false, md_need_t::BOOK, volume, route)) route.order_handler->aggressive_limit_order(now_nano(), volume);
}

void td_console_t::gfd_limit_order(const std::string& contract, int64_t volume, double price)
{
    route_t route;
    if (find_route(contract, "gfd_limit_order", false, md_need_t::NONE, volume, route)) route.order_handler->gfd_limit_order(now_nano(), volume, price);
}

void td_console_t::place_limit_order(const std::string& contract, int64_t volume, double price, int32_t time_cond)
{
    route_t route;
    if (find_route(contract, "place_limit_order", false, md_need_t::NONE, volume, route))
    {
        route.order_handler->place_limit_order(now_nano(), volume, price, static_cast<place_order_t::time_condition_t>(time_cond));
    }
}

void td_console_t::place_losswin_limit_order(const std::string& contract, int64_t volume, double target_price, double profit_px, double loss_px)
{
    route_t route;
    if (find_route(contract, "place_losswin_limit_order", true, md_need_t::ACK, volume, route))
    {
        PLOUTUS_LOGI("{} losswin limit {} volume={} target_price={} profit_px={} loss_px={}", k_log_tag, contract, volume, target_price, profit_px, loss_px);
        route.losswin->place_limit_order(now_nano(), volume, target_price, profit_px, loss_px);
    }
}

void td_console_t::place_losswin_market_order(const std::string& contract, int64_t volume, double profit_px, double loss_px)
{
    route_t route;
    if (find_route(contract, "place_losswin_market_order", true, md_need_t::BOOK, volume, route))
    {
        PLOUTUS_LOGI("{} losswin market {} volume={} profit_px={} loss_px={}", k_log_tag, contract, volume, profit_px, loss_px);
        route.losswin->place_market_order(now_nano(), volume, profit_px, loss_px);
    }
}

void td_console_t::place_losswin_win_order(const std::string& contract, int64_t volume, double filled_price, double profit_px, double loss_px)
{
    route_t route;
    if (find_route(contract, "place_losswin_win_order", true, md_need_t::ACK, volume, route))
    {
        PLOUTUS_LOGI("{} losswin win {} volume={} filled_price={} profit_px={} loss_px={}", k_log_tag, contract, volume, filled_price, profit_px, loss_px);
        route.losswin->place_win_order(now_nano(), volume, filled_price, profit_px, loss_px);
    }
}

void td_console_t::place_losswin_loss_order(const std::string& contract, int64_t volume, double filled_price, double loss_px)
{
    route_t route;
    // 发出去的是 -volume，按它的方向检查对手价
    if (find_route(contract, "place_losswin_loss_order", true, md_need_t::BOOK, -volume, route))
    {
        PLOUTUS_LOGI("{} losswin loss {} volume={} filled_price={} loss_px={}", k_log_tag, contract, volume, filled_price, loss_px);
        route.losswin->place_loss_order(now_nano(), volume, filled_price, loss_px);
    }
}

void td_console_t::place_flat_order()
{
    if (!require_ss("place_flat_order")) return;

    size_t dropped = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& entry : contracts_)
        {
            dropped += entry.second.pending.size();
            entry.second.pending.clear();
        }
        awaiting_flat_position_ = true;
    }

    if (dropped != 0)
    {
        PLOUTUS_LOGW("{} flat: dropped {} queued order(s) not sent yet", k_log_tag, dropped);
    }
    PLOUTUS_LOGI("{} flat: querying positions", k_log_tag);
    query_order("", query_order_t::POSITION);
}

void td_console_t::change_position(const std::string& contract1, int64_t volume1, const std::string& contract2, int64_t volume2)
{
    if (!require_ss("change_position")) return;

    if (contract1 == contract2)
    {
        PLOUTUS_LOGW("{} change_position: both legs are {}, nothing queued", k_log_tag, contract1);
        return;
    }

    PLOUTUS_LOGI("{} change_position {} {} / {} {}", k_log_tag, contract1, volume1, contract2, volume2);
    if (volume1 != 0)
    {
        queue_market_orders(contract1, { volume1 }, "SWITCH");
    }

    if (volume2 != 0)
    {
        queue_market_orders(contract2, { volume2 }, "SWITCH");
    }
}

void td_console_t::on_position(const query_position_t& position)
{
    // 同一合约可能有多行（上期所今仓 / 昨仓分行，多空分行）：多、空两边分别汇总
    std::map<std::string, std::pair<int64_t, int64_t>> sides;
    PLOUTUS_LOGI("{} query position result rows={}", k_log_tag, position.info_size());
    for (const auto& info : position.info())
    {
        const int64_t volume = row_position(info);
        PLOUTUS_LOGI("{} contract {} pos {} yd {} today {} x_enter {}", k_log_tag, info.contract(), volume,
            info.ydposition(), info.todayposition(), info.opencost());
        if (info.contract().empty() || volume == 0) continue;

        auto& side = sides[info.contract()];
        (volume > 0 ? side.first : side.second) += volume;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!awaiting_flat_position_) return;
        awaiting_flat_position_ = false;
    }

    if (position.has_succeed() && !position.succeed())
    {
        PLOUTUS_LOGW("{} flat: position query failed, nothing flattened", k_log_tag);
        return;
    }

    if (sides.empty())
    {
        PLOUTUS_LOGI("{} flat: no position", k_log_tag);
        return;
    }

    for (const auto& [contract, side] : sides)
    {
        // 锁仓（多空都有）时两边各平各的：按净量下一笔，Ts 只平掉一边，另一边还挂着
        std::vector<int64_t> volumes;
        if (side.first > 0) volumes.push_back(-side.first);

        if (side.second < 0) volumes.push_back(-side.second);
        queue_market_orders(contract, volumes, "Flat");
    }
}

void td_console_t::queue_market_orders(const std::string& contract, const std::vector<int64_t>& volumes, const std::string& tag)
{
    add_contract(contract, tag, LOSSWIN);

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = contracts_.find(contract);
    if (it == contracts_.end())
    {
        PLOUTUS_LOGW("{} {} {}: contract not added, {} order(s) skipped", k_log_tag, tag, contract, volumes.size());
        return;
    }

    auto& entry = it->second;
    if (!entry.losswin)
    {
        PLOUTUS_LOGW("{} {} {}: added as ORDERHAND, these orders need LOSSWIN; {} order(s) skipped",
            k_log_tag, tag, contract, volumes.size());
        return;
    }

    if (entry.md_state == md_state_t::REJECTED)
    {
        PLOUTUS_LOGW("{} {} {}: market data subscription was rejected, {} order(s) skipped", k_log_tag, tag, contract, volumes.size());
        return;
    }

    if (!entry.pending.empty())
    {
        PLOUTUS_LOGW("{} {} {}: replaces {} queued order(s) not sent yet", k_log_tag, tag, contract, entry.pending.size());
    }

    entry.pending.assign(volumes.begin(), volumes.end());
    for (const auto volume : volumes)
    {
        PLOUTUS_LOGI("{} {} {}: queued market order volume={}, sent on market data", k_log_tag, tag, contract, volume);
    }
}

void td_console_t::on_market_data(const std::string& contract, const msg_t& msg)
{
    std::shared_ptr<losswin_handler_t> losswin;
    int64_t volume = 0;
    size_t left = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = contracts_.find(contract);
        if (it == contracts_.end()) return;

        auto& entry = it->second;
        if (msg.type == msg_t::ACK_MKT)
        {
            const auto* md = static_cast<const ploutus::types::market_data_t*>(msg.buf);
            const bool accepted = md != nullptr && md->is_accept;
            entry.md = accepted ? md : nullptr;
            entry.md_state = accepted ? md_state_t::ACCEPTED : md_state_t::REJECTED;
            entry.has_tick = false;
            if (!accepted)
            {
                PLOUTUS_LOGW("{} {}: market data subscription rejected, {} queued order(s) dropped", k_log_tag, contract, entry.pending.size());
                entry.pending.clear();
            }
            return;
        }

        if (entry.md_state != md_state_t::ACCEPTED) return;

        entry.has_tick = true;
        // 每笔 tick 发一笔：锁仓时两边的平仓单同时在途会被 Ts 当成自成交拒掉
        if (entry.pending.empty() || !book_ready(entry, entry.pending.front())) return;

        volume = entry.pending.front();
        entry.pending.pop_front();
        left = entry.pending.size();
        losswin = entry.losswin;
    }

    PLOUTUS_LOGI("{} {}: send queued market order volume={} ({} left)", k_log_tag, contract, volume, left);
    // place_loss_order(v) 是"市价平掉已有仓位 v"，发出去的是 -v
    losswin->place_loss_order(now_nano(), -volume, 0.0, 0.0);
}

bool td_console_t::find_route(const std::string& contract, const char* what, bool need_losswin, md_need_t need, int64_t volume, route_t& route) const
{
    if (!require_ss(what)) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = contracts_.find(contract);
    if (it == contracts_.end())
    {
        PLOUTUS_LOGW("{} {} {}: contract not added (call add_contract first)", k_log_tag, what, contract);
        return false;
    }

    const auto& entry = it->second;
    if (need_losswin && !entry.losswin)
    {
        PLOUTUS_LOGW("{} {} {}: added as ORDERHAND, needs LOSSWIN", k_log_tag, what, contract);
        return false;
    }

    if (need != md_need_t::NONE && entry.md_state != md_state_t::ACCEPTED)
    {
        PLOUTUS_LOGW("{} {} {}: no market data yet ({})", k_log_tag, what, contract,
            entry.md_state == md_state_t::REJECTED ? "subscription rejected" : "waiting for ACK_MKT");
        return false;
    }

    if (need == md_need_t::BOOK && !book_ready(entry, volume))
    {
        PLOUTUS_LOGW("{} {} {}: no {} price to trade against yet", k_log_tag, what, contract, volume > 0 ? "ask" : "bid");
        return false;
    }

    route.order_handler = entry.order_handler;
    route.losswin = entry.losswin;
    return true;
}

bool td_console_t::require_ss(const char* what) const
{
    if (ss_) return true;

    PLOUTUS_LOGW("{} {}: console was created without Ss (new_console(td)), only place_order / cancel_order / query_order work", k_log_tag, what);
    return false;
}

bool td_console_t::book_ready(const contract_t& entry, int64_t volume)
{
    if (!entry.has_tick || entry.md == nullptr || volume == 0) return false;

    const auto md = entry.md->snapshot();
    return volume > 0 ? md.ask[0].price > 0.0 : md.bid[0].price > 0.0;
}
