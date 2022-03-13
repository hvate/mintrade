/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Zyan Wu
 */

#include "self_trader_t.h"
#include "src/ploutus/time/calendar_time_t.h"
#include "src/ploutus/protobuf/order_result_op_t.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include <map>
#include <mutex>
#include <vector>
#include <algorithm>

using namespace ploutus::time;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

std::shared_ptr<self_trader_t> self_trader_t::new_self_trader(const std::string & contract, std::shared_ptr<i::sender_i> ts, std::shared_ptr<i::sender_i> ss)
{
    static std::mutex _m;
    static std::map<std::string, std::shared_ptr<self_trader_t>> _contract2st;
    std::unique_lock<std::mutex> lock(_m);
    if (_contract2st.find(contract) == _contract2st.end())
    {
        _contract2st[contract].reset(new self_trader_t{ts});
        subscription_t sub_mkt;
        sub_mkt.set_name(contract);
        sub_mkt.set_is_local(true);
        msg_t msg{msg_t::SUB_MKT, &sub_mkt};
        ss->send(msg, _contract2st[contract]);
    }
    return _contract2st[contract];
}

self_trader_t::self_trader_t(std::shared_ptr<i::sender_i> ts)
    : ts_{ts},
      sm_{strategy_manager_t::new_strategy_manager(std::shared_ptr<order_handler_i>{})}
{
}

self_trader_t::~self_trader_t()
{
}

void self_trader_t::add_record(uint64_t lid, const protobuf::place_order_t & place_order, const protobuf::order_result_t & order_result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    lid2record_[lid].order = place_order;
    lid2record_[lid].result = order_result;
    waiting_lids_.push_back(lid);
}

void self_trader_t::send(protobuf::msg_t & msg, std::shared_ptr<i::receptor_i> receptor)
{
    if (msg.type == protobuf::msg_t::ABT_ORD)
    {

    }
    else if (msg.type == protobuf::msg_t::PLC_ORD)
    {
        auto now = calendar_time_t::local_time().nano_since_epoch();
        auto id = id_++;
        auto & place_order = *static_cast<place_order_t*>(msg.buf);
        order_result_op_t order_result;
        order_result.init(place_order, id, now);
        add_record(id, place_order, order_result);
        sm_->add(id, receptor);
        receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
    }
}

void self_trader_t::recv(const protobuf::msg_t & msg)
{
    if (msg.type == msg_t::ACK_MKT)
    {
        market_data_ = static_cast<ploutus::signal::market_data_t *>(msg.buf);
        return;
    }
    else if (msg.type == msg_t::PUB_MKT)
    {
        self_trade();
        uint64_t now = market_data_->timestamps.exchange;
        place_orders_before(now);
    }
    else
    {
        assert(msg.type == msg_t::ORD_STS);
        const order_result_t & result = *static_cast<order_result_t*>(msg.buf);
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

static const uint64_t INVALID_LID = UINT64_MAX;

void self_trader_t::handle_new(const order_result_t & result)
{
    if (result.done())
    {
        lid_ = INVALID_LID;
        return;
    }
    auto rid = result.local_id();
    lid2rid_[lid_] = rid;
    rid2lid_[rid] = lid_;
}

void self_trader_t::relay_result(const order_result_t & result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    auto rid = result.local_id();
    if (rid2lid_.find(rid) == rid2lid_.end())
    {
       return;
    }

    auto lid = rid2lid_[rid];
    auto & record = lid2record_[lid];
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
        rid2lid_.erase(rid);
        lid2rid_.erase(lid);
    }
}

void self_trader_t::report_result_no_lock(record_t & record)
{
    sm_->on_result(record.result);
    if (record.result.done())
    {
       lid2record_.erase(record.result.local_id());
    }
}

void self_trader_t::place_order_no_lock(record_t & record)
{
   msg_t msg = {msg_t::PLC_ORD, &record.order};
   ts_->send(msg, shared_from_this());
}

void self_trader_t::place_orders_before(uint64_t now)
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto it = waiting_lids_.begin(); it != waiting_lids_.end();)
    {
        lid_ = (*it);
        auto & record = lid2record_[lid_];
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

void self_trader_t::find_bud_sell_lids(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids)
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto & lid : waiting_lids_)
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
    std::unique_lock<std::mutex> lock(mutex_);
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

void self_trader_t::accept_result_no_lock(record_t & record)
{
    record.result.set_status(order_result_t::ACCEPT);
    sm_->on_result(record.result);
}

void self_trader_t::update_result_no_lock(record_t & record, int64_t volume, double price)
{
    auto & result = static_cast<order_result_op_t&>(record.result);
    result.update(price, volume);
}

void self_trader_t::force_done_no_lock(record_t & record)
{
    auto & result = static_cast<order_result_op_t&>(record.result);
    result.force_done();
}

void self_trader_t::trade_no_lock(record_t & record, int64_t volume, double price)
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
        std::unique_lock<std::mutex> lock(mutex_);
        auto & buy_record = lid2record_[*bit];
        auto & sell_record = lid2record_[*sit];
        if (buy_record.order.price() < sell_record.order.price())
        {
            break;
        }
        const auto buy_volume = buy_record.order.volume();
        const auto sell_volume = sell_record.order.volume();
        const auto mid_price  = (buy_record.order.price() + sell_record.order.price()) / 2;
        int64_t volume = 0;
        if (buy_record.order.volume() >= -sell_record.order.volume())
        {
            volume = -sell_volume;
            ++sit;
        }

        if (buy_record.order.volume() <= -sell_record.order.volume())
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
    std::vector<uint64_t> buy_lids;
    std::vector<uint64_t> sell_lids;
    find_bud_sell_lids(buy_lids, sell_lids);
    sort_buy_sell_lids(buy_lids, sell_lids);
    match_trade(buy_lids, sell_lids);
}

