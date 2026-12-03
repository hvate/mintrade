/*
 * 2026 Hvate
 * All rights reserved.
 *
 * self_trader_t 实现 — 自成交模拟策略：订阅行情后根据配置自动 PLC_ORD 压测 Ts 链路。
 */

#include "self_trader_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_op_t.h"

#include <algorithm>

using namespace ploutus::time;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

static const uint64_t INVALID_LID = UINT64_MAX;

std::shared_ptr<self_trader_t> self_trader_t::new_self_trader(const std::string& contract, std::shared_ptr<i::sender_i> ts, std::shared_ptr<i::sender_i> ss)
{
    static std::mutex _mutex;
    static std::map<std::string, std::shared_ptr<self_trader_t>> _contract2st;
    std::unique_lock<std::mutex> lock(_mutex);
    if (_contract2st.find(contract) == _contract2st.end())
    {
        _contract2st[contract] = std::make_shared<self_trader_t>(ts);
        subscription_t sub_mkt;
        sub_mkt.set_name(contract);
        sub_mkt.set_is_local(true);
        msg_t msg{ msg_t::SUB_MKT, &sub_mkt };
        ss->send(msg, _contract2st[contract]);
    }
    return _contract2st[contract];
}

self_trader_t::self_trader_t(std::shared_ptr<i::sender_i> ts)
  : ts_{ts}, market_data_{nullptr}, 
    sm_{strategy_manager_t::new_strategy_manager(std::shared_ptr<order_handler_i>{})}
{
}

self_trader_t::~self_trader_t()
{
}

void self_trader_t::add_record(uint64_t lid, const protobuf::place_order_t& place_order, const protobuf::order_result_t& order_result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    lid2record_[lid].order = place_order;
    lid2record_[lid].result = order_result;
    waiting_lids_.push_back(lid);
}

void self_trader_t::send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor)
{
    if (msg.type == protobuf::msg_t::ABT_ORD)
    {
        const auto cancel = *static_cast<cancel_order_t*>(msg.buf);
        const auto lid = cancel.local_id();
        std::unique_lock<std::mutex> lock(mutex_);

        const auto waiting_it = std::find(waiting_lids_.begin(), waiting_lids_.end(), lid);
        if (waiting_it != waiting_lids_.end())
        {
            cancel_local_no_lock(lid, receptor);
            return;
        }

        const auto ts_it = lid2tsid_.find(lid);
        if (ts_it != lid2tsid_.end())
        {
            cancel_order_t ts_cancel;
            ts_cancel.set_local_id(ts_it->second);
            const auto record_it = lid2record_.find(lid);
            if (record_it != lid2record_.end())
            {
                ts_cancel.set_exchange_id(record_it->second.result.exchange_id());
            }
            else
            {
                ts_cancel.set_exchange_id(cancel.exchange_id());
            }

            msg_t ts_msg = { msg_t::ABT_ORD, &ts_cancel };
            ts_->send(ts_msg, shared_from_this());
            return;
        }

        reject_cancel_no_lock(lid, receptor);
    }
    else if (msg.type == protobuf::msg_t::PLC_ORD)
    {
        auto now = calendar_time_t::local_time().nano_since_epoch();
        auto id = id_++;
        auto& place_order = *static_cast<place_order_t*>(msg.buf);
        order_result_op_t order_result;
        order_result.init(place_order, id, now);
        add_record(id, place_order, order_result);
        sm_->add(id, receptor);
        receptor->recv(msg_t{ msg_t::ORD_STS, &order_result });
    }
}

void self_trader_t::recv(const protobuf::msg_t& msg)
{
    if (msg.type == msg_t::ACK_MKT)
    {
        market_data_ = static_cast<ploutus::signal::market_data_t*>(msg.buf);
        return;
    }
    else if (msg.type == msg_t::PUB_MKT)
    {
        self_trade();
        if (!market_data_)
        {
            PLOUTUS_LOGW("[self_trader_t] PUB_MKT received but market_data_ is null");
            return;
        }
        uint64_t now = market_data_->timestamps.exchange;
        place_orders_before(now);
    }
    else
    {
        assert(msg.type == msg_t::ORD_STS);
        const order_result_t& result = *static_cast<order_result_t*>(msg.buf);
        if (result.status() == order_result_t::NEW)
        {
           handle_new(result);
        }
        else
        {
           relay_result(result);
        }
    }
}

void self_trader_t::handle_new(const order_result_t& result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (result.done())
    {
        pending_forward_lids_.erase(
            std::remove(pending_forward_lids_.begin(), pending_forward_lids_.end(), lid_),
            pending_forward_lids_.end());
        lid_ = INVALID_LID;
        return;
    }

    bind_ts_id_no_lock(lid_, result.local_id());
    if (!result.exchange_id().empty())
    {
        lid2record_[lid_].result.set_exchange_id(result.exchange_id());
    }
}

void self_trader_t::relay_result(const order_result_t& result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    const auto ts_id = result.local_id();
    const auto ts_it = tsid2lid_.find(ts_id);
    if (ts_it == tsid2lid_.end())
    {
        return;
    }

    const auto lid = ts_it->second;
    auto& record = lid2record_[lid];
    if (record.result.target_vo() == record.order.volume())
    {
        record.result = result;
        record.result.set_local_id(lid);
    }
    else
    {
        switch (result.status())
        {
            case order_result_t::ACCEPT:
                record.result.set_exchange_id(result.exchange_id());
                return;

            case order_result_t::REJECT:
                break;

            default:
                update_result_no_lock(record, result.volume(), result.price());
                break;
        }

        if (result.done())
        {
            force_done_no_lock(record);
        }
    }

    report_result_no_lock(record);
    if (result.done())
    {
        tsid2lid_.erase(ts_id);
        lid2tsid_.erase(lid);
        rid2lid_.erase(ts_id);
        lid2rid_.erase(lid);

        pending_forward_lids_.erase(
            std::remove(pending_forward_lids_.begin(), pending_forward_lids_.end(), lid),
            pending_forward_lids_.end());
    }
}

void self_trader_t::report_result_no_lock(record_t& record)
{
    sm_->on_result(record.result);
    if (record.result.done())
    {
       lid2record_.erase(record.result.local_id());
    }
}

void self_trader_t::place_order_no_lock(record_t& record)
{
    pending_forward_lids_.push_back(lid_);
    msg_t msg = {msg_t::PLC_ORD, &record.order};
    ts_->send(msg, shared_from_this());
}

void self_trader_t::bind_ts_id_no_lock(lid_t lid, lid_t ts_id)
{
    lid2tsid_[lid] = ts_id;
    tsid2lid_[ts_id] = lid;
    lid2rid_[lid] = ts_id;
    rid2lid_[ts_id] = lid;

    pending_forward_lids_.erase(
        std::remove(pending_forward_lids_.begin(), pending_forward_lids_.end(), lid),
        pending_forward_lids_.end());
}

void self_trader_t::cancel_local_no_lock(lid_t lid, std::shared_ptr<i::receptor_i> receptor)
{
    const auto record_it = lid2record_.find(lid);
    if (record_it == lid2record_.end() || record_it->second.result.done())
    {
        reject_cancel_no_lock(lid, receptor);
        return;
    }

    auto& record = record_it->second;
    force_done_no_lock(record);
    report_result_no_lock(record);
    waiting_lids_.erase(
        std::remove(waiting_lids_.begin(), waiting_lids_.end(), lid),
        waiting_lids_.end());
    pending_forward_lids_.erase(
        std::remove(pending_forward_lids_.begin(), pending_forward_lids_.end(), lid),
        pending_forward_lids_.end());
}

void self_trader_t::reject_cancel_no_lock(lid_t lid, std::shared_ptr<i::receptor_i> receptor)
{
    PLOUTUS_LOGW("self_trader cancel rejected local_id={}", lid);

    order_result_op_t reject_result;
    const auto record_it = lid2record_.find(lid);
    if (record_it != lid2record_.end())
    {
        reject_result = static_cast<order_result_op_t&>(record_it->second.result);
    }
    else
    {
        reject_result.set_local_id(lid);
        reject_result.set_contract("");
        reject_result.set_direction(place_order_t::OPEN);
        reject_result.set_time_condition(place_order_t::IOC);
        reject_result.set_remain_volume(0);
        reject_result.set_filled_volume(0);
        reject_result.set_cancel_volume(0);
        reject_result.set_target_px(0.0);
        reject_result.set_target_vo(0);
    }

    reject_result.set_local_id(lid);
    reject_result.set_status(order_result_t::REJECT);
    reject_result.set_done(true);
    receptor->recv(msg_t{msg_t::ORD_STS, &reject_result});
}

void self_trader_t::place_orders_before(uint64_t now)
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto it = waiting_lids_.begin(); it != waiting_lids_.end();)
    {
        lid_ = (*it);
        auto& record = lid2record_[lid_];
        if (record.order.timestamp() < now)
        {
            if (record.order.volume() == 0)
            {
                it = waiting_lids_.erase(it);
                continue;
            }
            else
            {
                place_order_no_lock(record);
                if (lid_ != INVALID_LID)
                {
                    it = waiting_lids_.erase(it);
                    continue;
                }
            }
        }
        ++it;
    }
}

void self_trader_t::find_buy_sell_lids(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids)
{
    for (auto& lid : waiting_lids_)
    {
        if (lid2record_[lid].order.volume() > 0)
        {
            buy_lids.push_back(lid);
        }
        else
        {
            sell_lids.push_back(lid);
        }
    }
}

void self_trader_t::sort_buy_sell_lids(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids)
{
    auto price_less =
        [this](uint64_t lid1, uint64_t lid2)
        {
            auto price1 = this->lid2record_[lid1].order.price();
            auto price2 = this->lid2record_[lid2].order.price();
            return price1 < price2;
        };

    auto price_more =
        [this](uint64_t lid1, uint64_t lid2)
        {
            auto price1 = this->lid2record_[lid1].order.price();
            auto price2 = this->lid2record_[lid2].order.price();
            return price1 > price2;
        };

    std::sort(buy_lids.begin(), buy_lids.end(), price_less);
    std::sort(sell_lids.begin(), sell_lids.end(), price_more);
}

void self_trader_t::accept_result_no_lock(record_t& record)
{
    record.result.set_status(order_result_t::ACCEPT);
    sm_->on_result(record.result);
}

void self_trader_t::update_result_no_lock(record_t& record, int64_t volume, double price)
{
    auto& result = static_cast<order_result_op_t&>(record.result);
    result.update(price, volume);
}

void self_trader_t::force_done_no_lock(record_t& record)
{
    auto& result = static_cast<order_result_op_t&>(record.result);
    result.force_done();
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

void self_trader_t::match_trade(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids)
{
    for (auto bit = buy_lids.rbegin(), sit = sell_lids.rbegin(); bit != buy_lids.rend() && sit != sell_lids.rend();)
    {
        auto& buy_record = lid2record_[*bit];
        auto& sell_record = lid2record_[*sit];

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
            ++sit;
            if (buy_record.order.volume() <= -sell_record.order.volume())
            {
                //完全匹配，两边都消耗完
                ++bit;
            }
        }
        else
        {
            volume = buy_volume;
            ++bit;
        }

        buy_record.order.set_volume(buy_volume - volume);
        sell_record.order.set_volume(sell_volume + volume);
        trade_no_lock(buy_record, volume, mid_price);
        trade_no_lock(sell_record, -volume, mid_price);
    }
}

void self_trader_t::self_trade(void)
{
    std::unique_lock<std::mutex> lock(mutex_);
    std::vector<uint64_t> buy_lids;
    std::vector<uint64_t> sell_lids;
    find_buy_sell_lids(buy_lids, sell_lids);
    sort_buy_sell_lids(buy_lids, sell_lids);
    match_trade(buy_lids, sell_lids);
}

