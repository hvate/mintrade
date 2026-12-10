/*
 * 2026 Hvate
 * All rights reserved.
 *
 * self_trader_t 实现 — 本地撮合层，说明见 self_trader_t.h。
 */

#include "self_trader_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_ops.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace ploutus::time;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

class self_trader_t::forwarded_order_receptor_t final : public order_owner_receptor_i
{
    public:
        forwarded_order_receptor_t(std::weak_ptr<self_trader_t> owner, self_id_t self_id)
          : owner_(std::move(owner)), self_id_(self_id)
        {
        }

        void recv(const msg_t& msg) override
        {
            if (auto owner = owner_.lock(); owner && msg.type == msg_t::ORD_STS)
            {
                owner->on_forwarded_report(self_id_, *static_cast<const order_result_t*>(msg.buf));
            }
        }

        std::shared_ptr<receptor_i> order_owner() const override
        {
            return owner_.lock();
        }

    private:
        std::weak_ptr<self_trader_t> owner_;
        self_id_t self_id_;
};

std::shared_ptr<self_trader_t> self_trader_t::new_self_trader(const std::string& contract, std::shared_ptr<i::sender_i> ts, std::shared_ptr<i::sender_i> ss)
{
    // 按 (Ts 实例, 合约) 区分：同一进程里多个 Ts（如不同账户）不会共用同一个本地撮合器；
    // 只存 weak_ptr，调用方都释放后条目自动失效
    struct entry_t
    {
        std::weak_ptr<i::sender_i> ts;
        std::weak_ptr<self_trader_t> self_trader;
    };
    static std::mutex _mutex;
    static std::map<std::pair<const i::sender_i*, std::string>, entry_t> _key2st;
    std::unique_lock<std::mutex> lock(_mutex);

    for (auto it = _key2st.begin(); it != _key2st.end(); )
    {
        if (it->second.ts.expired() || it->second.self_trader.expired())
        {
            it = _key2st.erase(it);
        }
        else
        {
            ++it;
        }
    }

    const auto key = std::make_pair(static_cast<const i::sender_i*>(ts.get()), contract);
    if (auto it = _key2st.find(key); it != _key2st.end())
    {
        // ts 指针相同且仍存活才复用，避免旧 Ts 释放后地址被新 Ts 复用
        if (auto existing = it->second.self_trader.lock(); existing && it->second.ts.lock() == ts)
        {
            return existing;
        }
    }

    auto self_trader = std::make_shared<self_trader_t>(ts);
    _key2st[key] = entry_t{ ts, self_trader };
    subscription_t sub_mkt;
    sub_mkt.set_name(contract);
    sub_mkt.set_is_local(true);
    msg_t msg{ msg_t::SUB_MKT, &sub_mkt };
    ss->send(msg, self_trader);
    return self_trader;
}

self_trader_t::self_trader_t(std::shared_ptr<i::sender_i> ts)
  : ts_{ts}, market_data_{nullptr},
    router_{std::make_shared<order_router_t>()}
{
}

self_trader_t::~self_trader_t()
{
}

void self_trader_t::add_record(self_id_t self_id, const protobuf::place_order_t& place_order, const protobuf::order_result_t& order_result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    lid2record_[self_id].order = place_order;
    lid2record_[self_id].result.CopyFrom(order_result);
    unsent_ids_.push_back(self_id);
}

void self_trader_t::send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor)
{
    switch (msg.type)
    {
        case msg_t::ABT_ORD:
            cancel_order(*static_cast<cancel_order_t*>(msg.buf), receptor);
            break;

        case msg_t::PLC_ORD:
            place_order(*static_cast<place_order_t*>(msg.buf), receptor);
            break;

        default:
            PLOUTUS_LOGW("[self_trader] send: unexpected msg type={}", msg.type);
            break;
    }
}

void self_trader_t::cancel_order(const cancel_order_t& cancel, const std::shared_ptr<i::receptor_i>& receptor)
{
    const auto self_id = cancel.local_id();
    std::unique_lock<std::mutex> lock(mutex_);

    if (!receptor || !router_->owns(self_id, receptor))
    {
        if (receptor)
        {
            reject_cancel_no_lock(self_id, receptor);
        }
        auto outgoing = take_outbox_no_lock();
        lock.unlock();
        deliver(outgoing);
        return;
    }

    const auto unsent_it = std::find(unsent_ids_.begin(), unsent_ids_.end(), self_id);
    if (unsent_it != unsent_ids_.end())
    {
        cancel_local_no_lock(self_id, receptor);
        auto outgoing = take_outbox_no_lock();
        lock.unlock();
        deliver(outgoing);
        return;
    }

    const auto record_it = lid2record_.find(self_id);
    if (record_it != lid2record_.end() && record_it->second.ts_receptor)
    {
        auto& record = record_it->second;
        const auto ts_it = lid2tsid_.find(self_id);
        if (ts_it == lid2tsid_.end())
        {
            record.cancel_requested = true;
            return;
        }

        cancel_order_t ts_cancel;
        ts_cancel.set_local_id(ts_it->second);
        ts_cancel.set_exchange_id(record.result.exchange_id());
        const auto ts_receptor = record.ts_receptor;
        lock.unlock();
        msg_t ts_msg = { msg_t::ABT_ORD, &ts_cancel };
        ts_->send(ts_msg, ts_receptor);
        return;
    }

    reject_cancel_no_lock(self_id, receptor);
    auto outgoing = take_outbox_no_lock();
    lock.unlock();
    deliver(outgoing);
}

void self_trader_t::place_order(const place_order_t& order, const std::shared_ptr<i::receptor_i>& receptor)
{
    auto now = calendar_time_t::local_time().nano_since_epoch();
    auto id = next_self_id_++;
    order_result_t order_result;
    init_order_result(order_result, order, id, now);
    router_->add(id, receptor);
    add_record(id, order, order_result);
    receptor->recv(msg_t{ msg_t::ORD_STS, &order_result });
}

void self_trader_t::recv(const protobuf::msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_MKT:
            market_data_ = static_cast<ploutus::types::market_data_t*>(msg.buf);
            break;

        case msg_t::PUB_MKT:
            match_unsent_orders();
            if (!market_data_)
            {
                PLOUTUS_LOGW("[self_trader] PUB_MKT received but market_data_ is null");
                break;
            }
            send_unsent_orders_before(market_data_->timestamps.exchange);
            break;

        case msg_t::ORD_STS:
            relay_result(*static_cast<const order_result_t*>(msg.buf));
            break;

        default:
            PLOUTUS_LOGW("[self_trader] recv: unexpected msg type={}", msg.type);
            break;
    }
}

void self_trader_t::relay_result(const order_result_t& result)
{
    self_id_t self_id;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto ts_it = tsid2lid_.find(result.local_id());
        if (ts_it == tsid2lid_.end())
        {
            return;
        }
        self_id = ts_it->second;
    }
    on_forwarded_report(self_id, result);
}

void self_trader_t::on_forwarded_report(self_id_t self_id, const order_result_t& result)
{
    order_result_t relayed;
    bool should_relay = true;
    cancel_order_t deferred_cancel;
    std::shared_ptr<i::receptor_i> cancel_receptor;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = lid2record_.find(self_id);
        if (it == lid2record_.end() || !it->second.ts_receptor)
        {
            return;
        }

        auto& record = it->second;
        const auto ts_id = result.local_id();
        if (result.status() == order_result_t::NEW && result.done())
        {
            // 旧交易端用终态 NEW 表示本轮未接单，交给下一次行情重试。
            record.ts_receptor.reset();
            unsent_ids_.push_back(self_id);
            return;
        }

        lid2tsid_[self_id] = ts_id;
        tsid2lid_[ts_id] = self_id;
        if (!result.exchange_id().empty())
        {
            record.result.set_exchange_id(result.exchange_id());
        }

        if (result.status() == order_result_t::NEW)
        {
            return;
        }

        if (result.status() == order_result_t::CANCEL_REJECTED)
        {
            relayed = record.result;
            relayed.set_status(order_result_t::CANCEL_REJECTED);
            relayed.set_volume(0);
            relayed.set_cancel(0);
        }
        else if (record.result.target_vo() == record.order.volume())
        {
            record.result.CopyFrom(result);
            record.result.set_local_id(self_id);
            relayed = record.result;
        }
        else if (result.status() == order_result_t::ACCEPT)
        {
            // 已自撮合的订单此前已收到 ACCEPT。
            should_relay = false;
        }
        else
        {
            const auto previous_filled = record.result.filled_volume();
            const auto previous_canceled = record.result.cancel_volume();
            const double reported_price = result.price();
            const double fill_price = std::isfinite(reported_price) && reported_price > 0.0
                ? reported_price : result.avg_filled_px();
            if (result.status() != order_result_t::REJECT)
            {
                if (result.volume() != 0)
                {
                    update_result_no_lock(record, result.volume(), fill_price);
                }

                if (result.cancel() != 0)
                {
                    apply_cancel(record.result, result.cancel());
                }
            }

            if (result.done())
            {
                force_done_no_lock(record);
            }
            const auto filled_delta = record.result.filled_volume() - previous_filled;
            record.result.set_volume(filled_delta);
            record.result.set_cancel(record.result.cancel_volume() - previous_canceled);
            if (filled_delta != 0)
            {
                record.result.set_price(fill_price);
            }
            relayed = record.result;
        }

        if (result.done())
        {
            tsid2lid_.erase(ts_id);
            lid2tsid_.erase(self_id);
            lid2record_.erase(it);
        }
        else if (record.cancel_requested)
        {
            record.cancel_requested = false;
            deferred_cancel.set_local_id(ts_id);
            deferred_cancel.set_exchange_id(record.result.exchange_id());
            cancel_receptor = record.ts_receptor;
        }
    }

    if (should_relay)
    {
        router_->route(relayed);
    }

    if (cancel_receptor)
    {
        msg_t request = { msg_t::ABT_ORD, &deferred_cancel };
        ts_->send(request, cancel_receptor);
    }
}

void self_trader_t::report_result_no_lock(record_t& record)
{
    outbox_.push_back(outgoing_t{ record.result, nullptr });
    if (record.result.done())
    {
       lid2record_.erase(record.result.local_id());
    }
}

void self_trader_t::cancel_local_no_lock(self_id_t self_id, std::shared_ptr<i::receptor_i> receptor)
{
    const auto record_it = lid2record_.find(self_id);
    if (record_it == lid2record_.end() || record_it->second.result.done())
    {
        reject_cancel_no_lock(self_id, receptor);
        return;
    }

    auto& record = record_it->second;
    force_done_no_lock(record);
    report_result_no_lock(record);
    unsent_ids_.erase(
        std::remove(unsent_ids_.begin(), unsent_ids_.end(), self_id),
        unsent_ids_.end());
}

void self_trader_t::reject_cancel_no_lock(self_id_t self_id, std::shared_ptr<i::receptor_i> receptor)
{
    PLOUTUS_LOGW("[self_trader] self_trader cancel rejected local_id={}", self_id);
    outbox_.push_back(outgoing_t{ make_cancel_reject(self_id), std::move(receptor) });
}

std::vector<self_trader_t::outgoing_t> self_trader_t::take_outbox_no_lock()
{
    std::vector<outgoing_t> outgoing;
    outgoing.swap(outbox_);
    return outgoing;
}

void self_trader_t::deliver(std::vector<outgoing_t>& outgoing)
{
    for (auto& item : outgoing)
    {
        if (item.receptor)
        {
            item.receptor->recv(msg_t{ msg_t::ORD_STS, &item.result });
        }
        else
        {
            router_->route(item.result);
        }
    }
}

order_result_t self_trader_t::make_cancel_reject(self_id_t self_id)
{
    order_result_t reject_result;
    reject_result.set_exchange_id("");
    reject_result.set_contract("");
    reject_result.set_direction(place_order_t::OPEN);
    reject_result.set_time_condition(place_order_t::IOC);
    reject_result.set_remain_volume(0);
    reject_result.set_filled_volume(0);
    reject_result.set_cancel_volume(0);
    reject_result.set_target_px(0.0);
    reject_result.set_target_vo(0);
    reject_result.set_local_id(self_id);
    reject_result.set_status(order_result_t::REJECT);
    reject_result.set_done(true);
    return reject_result;
}

void self_trader_t::send_unsent_orders_before(uint64_t now)
{
    std::vector<std::pair<place_order_t, std::shared_ptr<i::receptor_i>>> submissions;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        for (auto it = unsent_ids_.begin(); it != unsent_ids_.end();)
        {
            const auto record_it = lid2record_.find(*it);
            if (record_it == lid2record_.end() || record_it->second.order.volume() == 0)
            {
                it = unsent_ids_.erase(it);
                continue;
            }

            auto& record = record_it->second;
            if (record.order.timestamp() < now)
            {
                record.ts_receptor = std::make_shared<forwarded_order_receptor_t>(weak_from_this(), *it);
                submissions.emplace_back(record.order, record.ts_receptor);
                it = unsent_ids_.erase(it);
                continue;
            }
            ++it;
        }
    }

    for (auto& [order, receptor] : submissions)
    {
        msg_t request = { msg_t::PLC_ORD, &order };
        ts_->send(request, receptor);
    }
}

void self_trader_t::collect_unsent_buys_sells(std::vector<self_id_t>& buy_ids, std::vector<self_id_t>& sell_ids)
{
    for (auto& self_id : unsent_ids_)
    {
        const auto record = lid2record_.find(self_id);
        if (record == lid2record_.end() || record->second.order.volume() == 0)
        {
            continue;
        }

        if (record->second.order.volume() > 0)
        {
            buy_ids.push_back(self_id);
        }
        else
        {
            sell_ids.push_back(self_id);
        }
    }
}

void self_trader_t::sort_by_match_priority(std::vector<self_id_t>& buy_ids, std::vector<self_id_t>& sell_ids)
{
    auto price_less =
        [this](uint64_t id1, uint64_t id2)
        {
            auto price1 = this->lid2record_[id1].order.price();
            auto price2 = this->lid2record_[id2].order.price();
            return price1 < price2;
        };

    auto price_more =
        [this](uint64_t id1, uint64_t id2)
        {
            auto price1 = this->lid2record_[id1].order.price();
            auto price2 = this->lid2record_[id2].order.price();
            return price1 > price2;
        };

    std::sort(buy_ids.begin(), buy_ids.end(), price_less);
    std::sort(sell_ids.begin(), sell_ids.end(), price_more);
}

void self_trader_t::accept_result_no_lock(record_t& record)
{
    record.result.set_status(order_result_t::ACCEPT);
    outbox_.push_back(outgoing_t{ record.result, nullptr });
}

void self_trader_t::update_result_no_lock(record_t& record, int64_t volume, double price)
{
    apply_fill(record.result, price, volume);
}

void self_trader_t::force_done_no_lock(record_t& record)
{
    force_done(record.result);
}

void self_trader_t::trade_no_lock(record_t& record, int64_t volume, double price)
{
    if (record.result.status() == order_result_t::NEW)
    {
        accept_result_no_lock(record);
    }

    update_result_no_lock(record, volume, price);
    report_result_no_lock(record);
}

void self_trader_t::match_crossing_orders(std::vector<self_id_t>& buy_ids, std::vector<self_id_t>& sell_ids)
{
    for (auto buy_it = buy_ids.rbegin(), sell_it = sell_ids.rbegin(); buy_it != buy_ids.rend() && sell_it != sell_ids.rend();)
    {
        auto& buy_record = lid2record_[*buy_it];
        auto& sell_record = lid2record_[*sell_it];

        if (buy_record.order.price() < sell_record.order.price())
        {
            break;
        }

        int64_t volume = 0;
        const auto buy_volume = buy_record.order.volume();
        const auto sell_volume = sell_record.order.volume();
        const auto mid_price  = (buy_record.order.price() + sell_record.order.price()) / 2;

        if (buy_record.order.volume() >= -sell_record.order.volume())
        {
            volume = -sell_volume;
            ++sell_it;
            if (buy_record.order.volume() <= -sell_record.order.volume())
            {
                //完全匹配，两边都消耗完
                ++buy_it;
            }
        }
        else
        {
            volume = buy_volume;
            ++buy_it;
        }

        buy_record.order.set_volume(buy_volume - volume);
        sell_record.order.set_volume(sell_volume + volume);
        trade_no_lock(buy_record, volume, mid_price);
        trade_no_lock(sell_record, -volume, mid_price);
    }
}

void self_trader_t::match_unsent_orders(void)
{
    std::vector<outgoing_t> outgoing;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        std::vector<self_id_t> buy_ids;
        std::vector<self_id_t> sell_ids;
        collect_unsent_buys_sells(buy_ids, sell_ids);
        sort_by_match_priority(buy_ids, sell_ids);
        match_crossing_orders(buy_ids, sell_ids);
        outgoing = take_outbox_no_lock();
    }
    // 解锁后再回调策略：策略可能在回调里继续下单/撤单
    deliver(outgoing);
}

