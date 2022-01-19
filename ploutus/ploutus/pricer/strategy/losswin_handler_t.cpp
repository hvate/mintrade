/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author, Ping Xu
 */

#include "losswin_handler_t.h"
#include "order_handler_t.h"
#include "../../log/logger_t.h"
#include "../../protobuf/msg_t.h"
#include <map>
#include "../../time/utils.h"
#include "../../utils/symbol_parser_t.h"
#include <cmath>

using namespace ploutus::pricer::strategy;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;
using ploutus::i::receptor_i;
using std::shared_ptr;
using std::weak_ptr;
using std::unique_lock;
using std::mutex;
using std::map;
using std::string;
using std::make_shared;
using ploutus::log::logger_t;
using ploutus::time::nano_to_string;
using ploutus::utils::symbol_parser_t;

losswin_handler_t::losswin_handler_t(
        std::shared_ptr<order_handler_t> order_handler,
        double multiplier):
    order_handler_(order_handler),
    market_data_(nullptr),
    tag_("[losswin_handler " + order_handler->get_strat() + "]"),
    contract_(order_handler->get_contract()),
    multiplier_(multiplier),
    local_id_{}
{
}

losswin_handler_t::losswin_handler_t(
    shared_ptr<order_handler_t> order_handler):
    losswin_handler_t(
            order_handler,
            symbol_parser_t::get_multiplier(
                symbol_parser_t::get_symbol(
                    order_handler->get_contract())))
{
}

shared_ptr<losswin_handler_t> losswin_handler_t::get_losswin(
        const string & key,
        shared_ptr<order_handler_t> order_handler)
{
    static mutex _mutex;
    static map<string, weak_ptr<losswin_handler_t>> _map;
    unique_lock<mutex> lock(_mutex);
    if (auto losswin = _map[key].lock())
    {
        return losswin;
    }
    auto losswin = make_shared<losswin_handler_t>(order_handler);
    _map[key] = losswin;
    return losswin;
}

shared_ptr<order_handler_t> losswin_handler_t::get_order_handler()
{
    return order_handler_;
}

losswin_handler_t::~losswin_handler_t()
{
}

void losswin_handler_t::subscribe()
{
    order_handler_->subscribe_from_losswin(shared_from_this());
}

void losswin_handler_t::unsubscribe()
{
    order_handler_->unsubscribe_from_losswin(shared_from_this());
}

void losswin_handler_t::place_adjust_orders(
    uint64_t timestamp,
    int64_t volume,
    double target_px,
    double take_profit,
    double stop_loss,
    double ticksize,
    double (&adjust)[5],
    std::vector<uint64_t> & order_id,
    std::string & tag)
{
    logger_t::verbose("{} [debug_adjust_orders] exch_time {} "
                      "volume {} target_px {} take_profit {} stop_loss {} "
                      "ticksize {} adjust[0] {}",
                      tag, nano_to_string(timestamp),
                      volume, target_px, take_profit, stop_loss,
                      ticksize, adjust[0]);

    for (uint64_t i=0; i<5; i++)
    {
        double adjust_tick = adjust[i];

        if (std::isnan(adjust_tick))
        {
            continue;
        }

        double entry_px = target_px;
        if (adjust_tick >=0)
        {
            entry_px = (volume>0 ?
                         target_px - adjust_tick * ticksize :
                         target_px + adjust_tick * ticksize);
        }
        double profit_px = (volume>0 ?
                            target_px + ticksize * take_profit :
                            target_px - ticksize * take_profit);
        double loss_px = (volume>0 ?
                          target_px - ticksize * stop_loss :
                          target_px + ticksize * stop_loss);

        uint64_t id;
        if (adjust_tick >=0)
        {
            id = place_limit_order(timestamp, volume, entry_px, profit_px, loss_px);
        }
        else
        {
            id = place_market_order(timestamp, volume, profit_px, loss_px);
        }
        order_id.push_back(id);

        logger_t::info("{} exch_time {} "
                       "adjust {} local_id {} "
                       "{}@{} profit {} loss {}",
                       tag, nano_to_string(timestamp),
                       adjust_tick, id, volume,
                       entry_px, profit_px, loss_px);
    }
}

uint64_t losswin_handler_t::place_market_order(
    uint64_t timestamp,
    int64_t volume,
    double profit_px,
    double loss_px)
{
    unique_lock<mutex> lock(mutex_);
    new_record_ = record_t{};
    new_record_.lid = local_id_++;
    new_record_.is_market = true;
    new_record_.is_profit = false;
    new_record_.is_stopped = false;
    new_record_.volume = volume;
    new_record_.target_px = (volume > 0 ?
                             market_data_->ask[0].price :
                             market_data_->bid[0].price);
    new_record_.profit_px = profit_px;
    new_record_.loss_px = loss_px;
    order_handler_->smart_market_order(timestamp, volume);
    return new_record_.lid;
}

uint64_t losswin_handler_t::place_limit_order(
    uint64_t timestamp,
    int64_t volume,
    double target_px,
    double profit_px,
    double loss_px)
{
    unique_lock<mutex> lock(mutex_);
    new_record_ = record_t{};
    new_record_.lid = local_id_++;
    new_record_.is_market = false;
    new_record_.is_profit = false;
    new_record_.is_stopped = false;
    new_record_.volume = volume;
    new_record_.target_px = target_px;
    new_record_.profit_px = profit_px;
    new_record_.loss_px = loss_px;
    order_handler_->gfd_limit_order(timestamp, volume, target_px);
    return new_record_.lid;
}

uint64_t losswin_handler_t::place_win_order(
        uint64_t timestamp,
        int64_t volume,
        double filled_px,
        double profit_px,
        double loss_px)
{
    unique_lock<mutex> lock(mutex_);
    record_t base{};
    base.lid = local_id_++;
    base.rid = -1;
    base.is_profit = false;
    base.is_stopped = false;
    base.volume = volume;
    base.profit_px = profit_px;
    base.loss_px = loss_px;
    base.result.set_done(true);
    base.result.set_local_id(base.lid);
    base.result.set_status(order_result_t::FILLED);
    base.result.set_filled_volume(base.volume);
    base.result.set_avg_filled_px(filled_px);
    records_.insert(base);
    place_profit(base, -volume);
    return base.lid;
}

uint64_t losswin_handler_t::place_loss_order(
        uint64_t timestamp,
        int64_t volume,
        double filled_px,
        double loss_px)
{
    unique_lock<mutex> lock(mutex_);
    record_t base{};
    base.lid = local_id_++;
    base.rid = -1;
    base.is_profit = false;
    base.is_stopped = true;
    base.volume = volume;
    base.profit_px = 0;
    base.loss_px = loss_px;
    base.result.set_done(true);
    base.result.set_local_id(base.lid);
    base.result.set_status(order_result_t::FILLED);
    base.result.set_filled_volume(base.volume);
    base.result.set_avg_filled_px(filled_px);
    records_.insert(base);
    place_flat(base, -volume);
    return base.lid;
}

void losswin_handler_t::terminate(uint64_t ticks)
{
    logger_t::warn("{} [terminate] {} {}",
                   tag_, nano_to_string(market_data_->timestamps.exchange), ticks);

    unique_lock<mutex> lock(mutex_);
    assert(ticks);
    term_ticks_ = ticks;
    for (auto & record : records_.get<lid>())
    {
        stop_order_nolock(record.lid);
    }
}

void losswin_handler_t::stop_order(uint64_t local_id)
{
    unique_lock<mutex> lock(mutex_);
    if (records_.get<lid>().find(local_id) == records_.get<lid>().end())
    {
        return;
    }
    stop_order_nolock(local_id);
}

void losswin_handler_t::stop_order_nolock(uint64_t local_id)
{
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;
    uint64_t timestamp = market_data_->timestamps.exchange;

    logger_t::info("{} [stop_order] {} {} {}/{}",
                   tag_, nano_to_string(timestamp), contract_,
                   bid, ask);

    auto record_it = records_.get<lid>().find(local_id);
    if (to_places_.find(local_id) != to_places_.end())
    {
        to_places_.erase(local_id);
        records_.get<lid>().erase(record_it);
        return;
    }
    auto & record = *record_it;
    if (record.is_stopped)
    {
        return;
    }
    to_profits_.erase(local_id);
    records_.get<lid>().modify(record_it, [](record_t &r){ r.is_stopped = true; });
    if (!record.result.done())
    {
        order_handler_->cancel_limit_order(record.rid);
    }
    for (auto & id : record.related_ids)
    {
        auto profit = profits_.find(id);
        if (profit != profits_.end()
                && !profit->second.result.done())
        {
            order_handler_->cancel_limit_order(id);
        }
    }
}

void losswin_handler_t::log_summary(std::vector<uint64_t> & base_id)
{
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;

    int64_t target_vol = 0;
    int64_t profit_vol = 0;
    int64_t flat_vol = 0;
    double target_turnover = 0.0;
    double profit_turnover = 0.0;
    double flat_turnover = 0.0;
    logger_t::info("{} [SUMMARY start] {} {}/{}",
                   tag_, contract_, bid, ask);
    for (auto & id : base_id)
    {
        //order is already removed
        if (removed_orders_.find(id)!=removed_orders_.end())
        {
            continue;
        }
        order_stat_t new_stat;
        log_order(id, new_stat);

        target_vol += new_stat.target_qty;
        target_turnover += (new_stat.target_qty!=0 ? new_stat.target_px*new_stat.target_qty : 0.0);
        profit_vol += new_stat.profit_qty;
        profit_turnover += (new_stat.profit_qty!=0 ? new_stat.profit_px*new_stat.profit_qty : 0.0);
        flat_vol += new_stat.flat_qty;
        flat_turnover += (new_stat.flat_qty!=0 ? new_stat.flat_px*new_stat.flat_qty : 0.0);
    }
    for (auto & it : removed_orders_)
    {
        auto & stat = it.second;
        target_vol += stat.target_qty;
        target_turnover += (stat.target_qty!=0 ? stat.target_px*stat.target_qty : 0.0);
        profit_vol += stat.profit_qty;
        profit_turnover += (stat.profit_qty!=0 ? stat.profit_px*stat.profit_qty : 0.0);
        flat_vol += stat.flat_qty;
        flat_turnover += (stat.flat_qty!=0 ? stat.flat_px*stat.flat_qty : 0.0);
    }
    flat_vol += term_vol_;
    flat_turnover += term_turnover_;
    int64_t vol = target_vol+profit_vol+flat_vol;
    double pnl = -(target_turnover+profit_turnover+flat_turnover);
    double target_px = (target_vol!=0 ? target_turnover/target_vol : NAN);
    double profit_px = (profit_vol!=0 ? profit_turnover/profit_vol : NAN);
    double flat_px = (flat_vol!=0 ? flat_turnover/flat_vol : NAN);
    if (vol!=0)
    {
        pnl += vol * (bid+ask)/2;
    }
    pnl = pnl * multiplier_;
    logger_t::info("{} [SUMMARY end] {} {}/{} "
                   "target {}@{} profit {}@{} flat {}@{} pnl {}",
                   tag_, contract_, bid, ask,
                   target_vol, target_px,
                   profit_vol, profit_px,
                   flat_vol, flat_px,  pnl);

}

void losswin_handler_t::log_order(
    uint64_t local_id, order_stat_t & stat)
{
    auto & record = *(records_.get<lid>().find(local_id));
    auto & result = record.result;
    logger_t::info("{} {} [target_order] px {}/{} f/c/r {}/{}/{}",
                   tag_,  contract_, result.target_px(), result.avg_filled_px(),
                   result.filled_volume(), result.cancel_volume(), result.remain_volume());

    stat.target_px = result.avg_filled_px();
    stat.target_qty = result.filled_volume();
    stat.profit_px = record.profit_px;
    stat.profit_qty = 0;
    stat.flat_px = 0;
    stat.flat_qty = 0;

    double flat_turnover = 0.0;
    for (auto & id : record.related_ids)
    {
        if (profits_.find(id) != profits_.end())
        {
            auto & r = profits_[id].result;
            logger_t::info("{} {} [profit_order] px {}/{} f/c/r {}/{}/{}",
                           tag_, contract_, r.target_px(), r.avg_filled_px(),
                           r.filled_volume(), r.cancel_volume(), r.remain_volume());

            stat.profit_qty += r.filled_volume();
        }
        else if (flats_.find(id) != profits_.end())
        {
            auto & r = flats_[id].result;
            logger_t::info("{} {} [flat_order] px{}/{} f/c/r {}/{}/{}",
                           tag_, contract_, r.target_px(), r.avg_filled_px(),
                           r.filled_volume(), r.cancel_volume(), r.remain_volume());

            stat.flat_qty += r.filled_volume();
            flat_turnover += stat.flat_qty* r.avg_filled_px();
        }
    }
    if (stat.flat_qty!=0)
    {
        stat.flat_px = flat_turnover / stat.flat_qty;
    }
}

void losswin_handler_t::handle_market()
{
    if (term_ticks_)
    {
        for (auto & it : to_flats_)
        {
            auto local_id = it.first;
            auto flat_volume = it.second;
            term_flat_ += flat_volume;
            logger_t::info("term_flat_ {} after + to_flat {} ", term_flat_, flat_volume);
            remove_order(local_id);
        }
        to_flats_.clear();
        place_terminate();
        return;
    }
    std::set<uint64_t> to_stops{};
    for (auto & record : records_.get<rid>())
    {
        if (record.is_stopped)
        {
            continue;
        }
        double bid = market_data_->bid[0].price;
        double ask = market_data_->ask[0].price;
        auto price = (bid + ask) / 2;
        if ((record.volume > 0 && price <= record.loss_px)
                || (record.volume < 0 && price >= record.loss_px))
        {
            to_stops.insert(record.lid);
        }
    }
    for (auto & lid: to_stops)
    {
        stop_order_nolock(lid);
    }

    std::map<uint64_t, int64_t> profits{}, flats{};
    std::set<uint64_t> places{};

    to_places_.swap(places);
    for (auto & local_id : places)
    {
        auto & record = (*records_.get<lid>().find(local_id));
        new_record_ = record;
        uint64_t timestamp = market_data_->timestamps.exchange;
        auto volume = new_record_.volume;
        if (new_record_.is_market)
        {
            new_record_.target_px = (volume > 0 ?
                    market_data_->ask[0].price :
                    market_data_->bid[0].price);
            order_handler_->smart_market_order(timestamp, volume);
        }
        else
        {
            order_handler_->gfd_limit_order(
                    timestamp, volume, new_record_.target_px);
        }
    }

    to_profits_.swap(profits);
    for (auto & it : profits)
    {
        auto & local_id = it.first;
        auto & record = (*records_.get<lid>().find(local_id));
        auto & volume = it.second;
        place_profit(record, volume);
    }


    to_flats_.swap(flats);
    for (auto & it : flats)
    {
        auto local_id = it.first;
        auto flat_volume = it.second;
        new_record_ = record_t{};
        new_record_.lid = local_id;
        new_record_.is_stopped = true;
        new_record_.is_profit = false;
        new_record_.volume = flat_volume;
        new_record_.related_ids.push_back(local_id);
        uint64_t timestamp = market_data_->timestamps.exchange;
        order_handler_->smart_market_order(
                timestamp, flat_volume);
        logger_t::info("{} {} {}/{} id {} FLAT volume {}",
                tag_, nano_to_string(timestamp),
                double(market_data_->bid[0].price),
                double(market_data_->ask[0].price),
                local_id,
                flat_volume);
    }
}

void losswin_handler_t::handle_new_order(const order_result_t & result)
{
    new_record_.rid = result.local_id();
    new_record_.result = result;
    if (result.done())
    {
        if (result.reason() == order_result_t::SELF_TRADE)
        {
            if (new_record_.is_profit)
            {
                to_profits_[new_record_.lid] += new_record_.volume;
            }
            else if (new_record_.is_stopped)
            {
                to_flats_[new_record_.lid] = new_record_.volume;
            }
            else
            {
                to_places_.insert(new_record_.lid);
                auto it = records_.get<lid>().find(new_record_.lid);
                if (it == records_.get<lid>().end())
                {
                    records_.insert(new_record_);
                }
            }
        }
        return;
    }
    if (new_record_.is_profit)
    {
        profits_[new_record_.rid] = new_record_;
        auto it = records_.get<lid>().find(new_record_.lid);
        records_.get<lid>().modify(
                it,
                [this] (record_t & r)
                {
                   r.related_ids.push_back(this->new_record_.rid);
                });
    }
    else if (new_record_.is_stopped)
    {
        flats_[new_record_.rid] = new_record_;
        auto it = records_.get<lid>().find(new_record_.lid);
        records_.get<lid>().modify(
                it,
                [this] (record_t & r)
                {
                   r.related_ids.push_back(this->new_record_.rid);
                });
    }
    else if (new_record_.is_term)
    {
        terms_.insert(new_record_.rid);
    }
    else
    {
        auto it = records_.get<lid>().find(new_record_.lid);
        if (it != records_.get<lid>().end())
        {
            records_.get<lid>().erase(it);
        }
        records_.insert(new_record_);
    }
}

void losswin_handler_t::place_profit(
        const record_t & base,
        int64_t volume)
{
    new_record_ = record_t{};
    new_record_.lid = base.lid;
    new_record_.is_stopped = false;
    new_record_.is_profit = true;
    new_record_.related_ids.push_back(base.lid);
    new_record_.volume = volume;
    uint64_t timestamp = market_data_->timestamps.exchange;
    auto & profit_px = base.profit_px;
    order_handler_->gfd_limit_order(
            timestamp, volume, profit_px);
    logger_t::warn("{} [place_profit] {} {} {}/{} "
                   "FILLED {} profit_px {}",
                   tag_,  nano_to_string(timestamp), contract_,
                   double(market_data_->bid[0].price),
                   double(market_data_->ask[0].price),
                   -volume, profit_px);
}

bool losswin_handler_t::handle_base_order(
        const order_result_t & result,
        order_result_t & local_result)
{
    auto local_id = result.local_id();
    auto last_it = records_.get<rid>().find(local_id);
    auto & last_record = *last_it;
    auto & last_result = last_record.result;
    local_result = result;
    local_result.set_local_id(last_record.lid);
    auto volume = result.filled_volume() - last_result.filled_volume();
    bool ret = false;
    if (volume)
    {
        if (new_record_.is_stopped == false)
        {
            place_profit(last_record, -volume);
        }
        ret = true;
    }
    records_.get<rid>().modify(
            last_it,
            [&local_result](record_t & r)
            {
                r.result = local_result;
            });
    return ret;
}

bool losswin_handler_t::is_order_done(uint64_t local_id)
{
    auto & record = *records_.get<lid>().find(local_id);
    if (!record.result.done())
    {
        return false;
    }
    for (auto & id : record.related_ids)
    {
        auto profit_it = profits_.find(id);
        auto flat_it = flats_.find(id);
        if (profit_it != profits_.end())
        {
            if (!profit_it->second.result.done())
            {
                return false;
            }
        }
        else if (flat_it != flats_.end())
        {
            if (!flat_it->second.result.done())
            {
                return false;
            }
        }
    }
    return true;
}

void losswin_handler_t::remove_order(uint64_t local_id)
{
    auto & record = *records_.get<lid>().find(local_id);
    order_stat_t new_stat;
    logger_t::info("{} [order removed]", tag_);
    log_order(local_id, new_stat);
    removed_orders_[local_id] = new_stat;

    for (auto & id : record.related_ids)
    {
        profits_.erase(id);
        flats_.erase(id);
    }
    records_.get<lid>().erase(local_id);
}

int64_t losswin_handler_t::calc_order_position(uint64_t local_id)
{
    auto & record = *records_.get<lid>().find(local_id);
    int64_t position = record.result.filled_volume();
    for (auto & id : record.related_ids)
    {
        auto profit_it = profits_.find(id);
        auto flat_it = flats_.find(id);
        if (profit_it != profits_.end())
        {
            position += profit_it->second.result.filled_volume();
        }
        else if (flat_it != flats_.end())
        {
            position += flat_it->second.result.filled_volume();
        }
    }
    return position;
}

void losswin_handler_t::place_flat(
        const record_t & base,
        int64_t volume)
{
    new_record_ = record_t{};
    new_record_.lid = base.lid;
    new_record_.is_stopped = true;
    new_record_.is_profit = false;
    new_record_.related_ids.push_back(base.lid);
    new_record_.volume = volume;
    uint64_t timestamp = market_data_->timestamps.exchange;
    order_handler_->smart_market_order(
            timestamp, volume);
}

void losswin_handler_t::place_terminate(void)
{
    uint64_t timestamp = market_data_->timestamps.exchange;
    assert(term_ticks_);
    new_record_ = record_t{};
    new_record_.is_term = true;
    if (term_ticks_ == 1)
    {
        if (term_flat_)
        {
            order_handler_->smart_market_order(
                    timestamp, term_flat_);
            logger_t::info("{} {} place all term: {}, ticks {}",
                           tag_, nano_to_string(timestamp), term_flat_, term_ticks_);
            term_flat_ = 0;
        }
    }
    else
    {
        int64_t volume = term_flat_ / static_cast<int64_t>(term_ticks_.load());
        term_flat_ -= volume;
        logger_t::info("{} {} place term: {}, remain term {}, ticks {}",
                       tag_, nano_to_string(timestamp), volume, term_flat_, term_ticks_);
        --term_ticks_;
        double price = volume > 0 ? market_data_->ask[0].price : market_data_->bid[0].price;
        if (volume)
        {
            order_handler_->place_limit_order(
                    timestamp, volume, price, place_order_t::IOC);
        }
    }
}

void losswin_handler_t::check_and_flat_order(uint64_t local_id)
{
    if (is_order_done(local_id))
    {
        auto & record = *records_.get<lid>().find(local_id);
        if (!record.is_stopped)
        {
            remove_order(local_id);
            return;
        }
        auto flat_volume = -calc_order_position(local_id);
        if (flat_volume == 0)
        {
            remove_order(local_id);
        }
        else if (term_ticks_)
        {
            remove_order(local_id);
            term_flat_ += flat_volume;
            logger_t::info("{} {} term flat: {} after + {}",
                           tag_, nano_to_string(market_data_->timestamps.exchange),
                           term_flat_, flat_volume);
        }
        else
        {
            to_flats_[local_id] = flat_volume;
        }
    }
}

bool losswin_handler_t::handle_result(
        const order_result_t & result,
        order_result_t & local_result)
{
    assert(market_data_);

    if (result.status() == order_result_t::NEW)
    {
        handle_new_order(result);
        return false;
    }

    uint64_t timestamp = market_data_->timestamps.exchange;
    auto local_id = result.local_id();
    unique_lock<mutex> lock(mutex_);
    bool base_order = false;
    if (records_.get<rid>().find(local_id) != records_.get<rid>().end())
    {
        if (handle_base_order(result, local_result))
        {
            return true;
        }
        local_id = local_result.local_id();
        base_order = true;
    }
    else if (profits_.find(local_id) != profits_.end())
    {
        auto & profit = profits_[local_id];
        auto volume = result.filled_volume() - profit.result.filled_volume();
        auto remain = result.remain_volume();
        if (volume!=0)
        {
            logger_t::warn("{} [profit_order] {} {} {}/{} FILLED {} remain {}",
                           tag_, nano_to_string(timestamp), contract_,
                           double(market_data_->bid[0].price),
                           double(market_data_->ask[0].price),
                           volume, remain);
        }
        profit.result = result;
        local_id = profit.related_ids[0];
    }
    else if (flats_.find(local_id) != flats_.end())
    {
        auto & flat = flats_[local_id];
        flat.result = result;
        local_id = flat.related_ids[0];
    }
    else if (terms_.find(local_id) != terms_.end())
    {
        if (result.done())
        {
            term_flat_ += result.cancel_volume();
            logger_t::info("{} {} term_flat_ {} after - cancel: {}",
                           tag_, nano_to_string(timestamp), term_flat_, result.cancel_volume());
            terms_.erase(local_id);
            if (result.filled_volume()!=0)
            {
                term_vol_ += result.filled_volume();
                term_turnover_ += result.avg_filled_px()*result.filled_volume();
            }
        }
        return false;
    }
    if (result.done())
    {
        check_and_flat_order(local_id);
        return base_order;
    }
    return false;
}

void losswin_handler_t::recv(const msg_t & msg)
{
    if (msg.type == msg_t::ACK_MKT)
    {
        market_data_ = static_cast<ploutus::signal::market_data_t *>(msg.buf);
        logger_t::info("{} ACK_MKT {}",
                       tag_, market_data_->contract);
        order_handler_->recv(msg);
        return;
    }
    else if (msg.type == msg_t::PUB_MKT)
    {
        order_handler_->recv(msg);
        unique_lock<mutex> lock(mutex_);
        handle_market();
        return;
    }
    assert(msg.type == msg_t::ORD_STS);
    order_result_t local_result;
    if (handle_result(
                *static_cast<const order_result_t *>(msg.buf),
                local_result))
    {
        msg_t local_message{msg_t::ORD_STS, &local_result};
        chain_recv(local_message);
    }
}


