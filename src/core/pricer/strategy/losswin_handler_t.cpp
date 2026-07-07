/*
 * 2026 Hvate
 * All rights reserved.
 *
 * losswin_handler_t 实现 — bracket 止盈止损单编排与 ORD_STS 状态机。
 *
 * 链路（use_losswin=true）：
 *   order_handler → losswin_handler → regression_t
 *   place_adjust_orders / place_limit_order 挂 entry+profit+loss；
 *   recv(ORD_STS) 跟踪 bracket，触价或 stop_order 时补平仓单。
 */

#include "losswin_handler_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/symbol_parser_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::protobuf::msg_t;
using ploutus::time::nano_to_string;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

losswin_handler_t::losswin_handler_t(std::shared_ptr<order_handler_t> order_handler, double multiplier)
    : local_id_(0),
      order_handler_(order_handler),
      multiplier_(multiplier),
      contract_(order_handler->get_contract()),
      market_data_(nullptr),
      tag_("[losswin_handler " + order_handler->get_strat() + "]"),
      term_vol_(0),
      term_turnover_(0),
      term_flat_(0),
      term_ticks_(0)
{
}

losswin_handler_t::losswin_handler_t(std::shared_ptr<order_handler_t> order_handler)
    : losswin_handler_t(order_handler, symbol_parser_t::get_multiplier(symbol_parser_t::get_symbol(order_handler->get_contract())))
{
}

std::shared_ptr<losswin_handler_t> losswin_handler_t::get_losswin(const std::string& key, std::shared_ptr<order_handler_t> order_handler)
{
    static std::mutex _mutex;
    static std::map<std::string, std::weak_ptr<losswin_handler_t>> _map;
    std::unique_lock<std::mutex> lock(_mutex);
    if (auto losswin = _map[key].lock())
    {
        return losswin;
    }

    auto losswin = std::make_shared<losswin_handler_t>(order_handler);
    _map[key] = losswin;
    return losswin;
}

std::shared_ptr<order_handler_t> losswin_handler_t::get_order_handler()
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

/** TOP/BAR_INTERVAL 等模式：按 adjust[0..4] 分批挂 limit/market bracket，id 写入 order_id。 */
void losswin_handler_t::place_adjust_orders(uint64_t timestamp, int64_t volume, double target_px, double take_profit, double stop_loss, double ticksize, double (&adjust)[5], std::vector<uint64_t>& order_id, std::string& tag)
{
    PLOUTUS_LOGD("{} [debug_adjust_orders] exch_time {} volume {} target_px {} take_profit {} stop_loss {} ticksize {} adjust[0] {}", tag, nano_to_string(timestamp), volume, target_px, take_profit, stop_loss, ticksize, adjust[0]);
    for (uint64_t i = 0; i < 5; i++)
    {
        double adjust_tick = adjust[i];

        if (std::isnan(adjust_tick))
        {
            continue;
        }

        double entry_px = target_px;
        if (adjust_tick >= 0)
        {
            entry_px = (volume > 0 ? target_px - adjust_tick * ticksize : target_px + adjust_tick * ticksize);
        }

        double profit_px = (volume > 0 ? target_px + ticksize * take_profit : target_px - ticksize * take_profit);
        double loss_px = (volume > 0 ? target_px - ticksize * stop_loss : target_px + ticksize * stop_loss);

        uint64_t id;
        if (adjust_tick >= 0)
        {
            id = place_limit_order(timestamp, volume, entry_px, profit_px, loss_px);
        }
        else
        {
            id = place_market_order(timestamp, volume, profit_px, loss_px);
        }

        order_id.push_back(id);
        PLOUTUS_LOGI("{} exch_time {} adjust {} local_id {} {}@{} profit {} loss {}", tag, nano_to_string(timestamp), adjust_tick, id, volume, entry_px, profit_px, loss_px);
    }
}

uint64_t losswin_handler_t::place_market_order(uint64_t timestamp, int64_t volume, double profit_px, double loss_px)
{
    uint64_t lid = 0;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        new_record_ = record_t{};
        new_record_.lid = local_id_++;
        new_record_.is_market = true;
        new_record_.is_profit = false;
        new_record_.is_stopped = false;
        new_record_.volume = volume;
        new_record_.target_px = (volume > 0 ? market_data_->ask[0].price.load() : market_data_->bid[0].price.load());
        new_record_.profit_px = profit_px;
        new_record_.loss_px = loss_px;
        lid = new_record_.lid;
    }

    order_handler_->smart_market_order(timestamp, volume);
    return lid;
}

uint64_t losswin_handler_t::place_limit_order(uint64_t timestamp, int64_t volume, double target_px, double profit_px, double loss_px)
{
    uint64_t lid = 0;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        new_record_ = record_t{};
        new_record_.lid = local_id_++;
        new_record_.is_market = false;
        new_record_.is_profit = false;
        new_record_.is_stopped = false;
        new_record_.volume = volume;
        new_record_.target_px = target_px;
        new_record_.profit_px = profit_px;
        new_record_.loss_px = loss_px;
        lid = new_record_.lid;
    }

    order_handler_->gfd_limit_order(timestamp, volume, target_px);
    return lid;
}

uint64_t losswin_handler_t::place_win_order(uint64_t timestamp, int64_t volume, double filled_px, double profit_px, double loss_px)
{
    std::unique_lock<std::mutex> lock(mutex_);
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

uint64_t losswin_handler_t::place_loss_order(uint64_t timestamp, int64_t volume, double filled_px, double loss_px)
{
    std::unique_lock<std::mutex> lock(mutex_);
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
    PLOUTUS_LOGW("{} [terminate] {} {}", tag_, nano_to_string(market_data_->timestamps.exchange), ticks);
    std::unique_lock<std::mutex> lock(mutex_);
    term_ticks_ = ticks;

    for (auto& record : records_.by_lid())
    {
        stop_order_nolock(record.lid);
    }
}

void losswin_handler_t::stop_order(uint64_t local_id)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (records_.by_lid().find(local_id) == records_.by_lid().end())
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

    PLOUTUS_LOGI("{} [stop_order] {} {} {}/{}", tag_, nano_to_string(timestamp), contract_, bid, ask);

    auto record_it = records_.by_lid().find(local_id);
    if (to_places_.find(local_id) != to_places_.end())
    {
        to_places_.erase(local_id);
        records_.by_lid().erase(record_it);
        return;
    }

    auto& record = *record_it;
    if (record.is_stopped)
    {
        return;
    }

    to_profits_.erase(local_id);
    records_.by_lid().modify(record_it, [](record_t &r) { r.is_stopped = true; });

    if (!record.result.done())
    {
        order_handler_->cancel_limit_order(record.rid);
    }

    for (auto& id : record.related_ids)
    {
        auto profit = profits_.find(id);
        if (profit != profits_.end() && !profit->second.result.done())
        {
            order_handler_->cancel_limit_order(id);
        }
    }
}

void losswin_handler_t::log_summary(std::vector<uint64_t>& base_id)
{
    double bid = market_data_->bid[0].price;
    double ask = market_data_->ask[0].price;

    int64_t flat_vol = 0;
    int64_t target_vol = 0;
    int64_t profit_vol = 0;
    double flat_turnover = 0.0;
    double target_turnover = 0.0;
    double profit_turnover = 0.0;
    PLOUTUS_LOGI("{} [SUMMARY start] {} {}/{}", tag_, contract_, bid, ask);

    for (auto& id : base_id)
    {
        //order is already removed
        if (removed_orders_.find(id) != removed_orders_.end())
        {
            continue;
        }
        order_stat_t new_stat;
        log_order(id, new_stat);

        target_vol += new_stat.target_qty;
        target_turnover += (new_stat.target_qty != 0 ? new_stat.target_px*new_stat.target_qty : 0.0);
        profit_vol += new_stat.profit_qty;
        profit_turnover += (new_stat.profit_qty != 0 ? new_stat.profit_px*new_stat.profit_qty : 0.0);
        flat_vol += new_stat.flat_qty;
        flat_turnover += (new_stat.flat_qty != 0 ? new_stat.flat_px*new_stat.flat_qty : 0.0);
    }

    for (auto& it : removed_orders_)
    {
        auto& stat = it.second;
        target_vol += stat.target_qty;
        target_turnover += (stat.target_qty != 0 ? stat.target_px*stat.target_qty : 0.0);
        profit_vol += stat.profit_qty;
        profit_turnover += (stat.profit_qty != 0 ? stat.profit_px*stat.profit_qty : 0.0);
        flat_vol += stat.flat_qty;
        flat_turnover += (stat.flat_qty != 0 ? stat.flat_px*stat.flat_qty : 0.0);
    }
    flat_vol += term_vol_;
    flat_turnover += term_turnover_;

    int64_t vol = target_vol+profit_vol+flat_vol;
    double  pnl = -(target_turnover+profit_turnover+flat_turnover);
    double flat_px = (flat_vol != 0 ? flat_turnover/flat_vol : NAN);
    double target_px = (target_vol != 0 ? target_turnover/target_vol : NAN);
    double profit_px = (profit_vol != 0 ? profit_turnover/profit_vol : NAN);

    if (vol != 0)
    {
        pnl += vol * (bid+ask)/2;
    }
    pnl = pnl * multiplier_;
    PLOUTUS_LOGI("{} [SUMMARY end] {} {}/{} target {}@{} profit {}@{} flat {}@{} pnl {}", tag_, contract_, bid, ask, target_vol, target_px, profit_vol, profit_px, flat_vol, flat_px,  pnl);
}

void losswin_handler_t::log_order(uint64_t local_id, order_stat_t& stat)
{
    auto& record = *(records_.by_lid().find(local_id));
    auto& result = record.result;
    PLOUTUS_LOGI("{} {} [target_order] px {}/{} f/c/r {}/{}/{}", tag_,  contract_, result.target_px(), 
        result.avg_filled_px(), result.filled_volume(), result.cancel_volume(), result.remain_volume());

    stat.flat_px = 0;
    stat.flat_qty = 0;
    stat.profit_qty = 0;
    stat.profit_px = record.profit_px;
    stat.target_px = result.avg_filled_px();
    stat.target_qty = result.filled_volume();

    double flat_turnover = 0.0;
    for (auto& id : record.related_ids)
    {
        if (profits_.find(id) != profits_.end())
        {
            auto& r = profits_[id].result;
            PLOUTUS_LOGI("{} {} [profit_order] px {}/{} f/c/r {}/{}/{}", tag_, contract_, r.target_px(), r.avg_filled_px(), r.filled_volume(), r.cancel_volume(), r.remain_volume());
            stat.profit_qty += r.filled_volume();
        }
        else if (flats_.find(id) != flats_.end())
        {
            auto & r = flats_[id].result;
            PLOUTUS_LOGI("{} {} [flat_order] px{}/{} f/c/r {}/{}/{}", tag_, contract_, r.target_px(), r.avg_filled_px(), r.filled_volume(), r.cancel_volume(), r.remain_volume());
            stat.flat_qty += r.filled_volume();
            flat_turnover += stat.flat_qty* r.avg_filled_px();
        }
    }

    if (stat.flat_qty != 0)
    {
        stat.flat_px = flat_turnover / stat.flat_qty;
    }
}

void losswin_handler_t::handle_market()
{
    if (term_ticks_)
    {
        for (auto& it : to_flats_)
        {
            auto local_id = it.first;
            auto flat_volume = it.second;
            term_flat_ += flat_volume;
            PLOUTUS_LOGI("term_flat_ {} after + to_flat {} ", term_flat_, flat_volume);
            remove_order(local_id);
        }

        to_flats_.clear();
        place_terminate();
        return;
    }

    std::set<uint64_t> to_stops{};
    for (auto& record : records_.by_rid())
    {
        if (record.is_stopped)
        {
            continue;
        }
        double bid = market_data_->bid[0].price;
        double ask = market_data_->ask[0].price;
        auto price = (bid + ask) / 2;
        if ((record.volume > 0 && price <= record.loss_px) || (record.volume < 0 && price >= record.loss_px))
        {
            to_stops.insert(record.lid);
        }
    }

    for (auto& lid: to_stops)
    {
        stop_order_nolock(lid);
    }

    std::set<uint64_t> places{};
    std::map<uint64_t, int64_t> profits{}, flats{};

    to_places_.swap(places);
    for (auto& local_id : places)
    {
        auto& record = (*records_.by_lid().find(local_id));
        new_record_ = record;
        uint64_t timestamp = market_data_->timestamps.exchange;
        auto volume = new_record_.volume;
        if (new_record_.is_market)
        {
            new_record_.target_px = (volume > 0 ? market_data_->ask[0].price : market_data_->bid[0].price);
            order_handler_->smart_market_order(timestamp, volume);
        }
        else
        {
            order_handler_->gfd_limit_order(timestamp, volume, new_record_.target_px);
        }
    }

    to_profits_.swap(profits);
    for (auto& it : profits)
    {
        auto& local_id = it.first;
        auto& record = (*records_.by_lid().find(local_id));
        auto& volume = it.second;
        place_profit(record, volume);
    }

    to_flats_.swap(flats);
    for (auto& it : flats)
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
        order_handler_->smart_market_order(timestamp, flat_volume);
        PLOUTUS_LOGI("{} {} {}/{} id {} FLAT volume {}", tag_, nano_to_string(timestamp), double(market_data_->bid[0].price), double(market_data_->ask[0].price), local_id, flat_volume);
    }
}

void losswin_handler_t::handle_new_order(const order_result_t& result)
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
                auto it = records_.by_lid().find(new_record_.lid);
                if (it == records_.by_lid().end())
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
        auto it = records_.by_lid().find(new_record_.lid);
        records_.by_lid().modify(it, [this] (record_t & r) { r.related_ids.push_back(this->new_record_.rid); });
    }
    else if (new_record_.is_stopped)
    {
        flats_[new_record_.rid] = new_record_;
        auto it = records_.by_lid().find(new_record_.lid);
        records_.by_lid().modify(it, [this] (record_t & r){ r.related_ids.push_back(this->new_record_.rid); });
    }
    else if (new_record_.is_term)
    {
        terms_.insert(new_record_.rid);
    }
    else
    {
        auto it = records_.by_lid().find(new_record_.lid);
        if (it != records_.by_lid().end())
        {
            records_.by_lid().erase(it);
        }

        records_.insert(new_record_);
    }
}

void losswin_handler_t::place_profit(const record_t& base, int64_t volume)
{
    new_record_ = record_t{};
    new_record_.lid = base.lid;
    new_record_.is_profit = true;
    new_record_.is_stopped = false;
    new_record_.related_ids.push_back(base.lid);
    new_record_.volume = volume;
    uint64_t timestamp = market_data_->timestamps.exchange;
    auto& profit_px = base.profit_px;

    order_handler_->gfd_limit_order(timestamp, volume, profit_px);

    PLOUTUS_LOGW("{} [place_profit] {} {} {}/{} FILLED {} profit_px {}",
        tag_, nano_to_string(timestamp), contract_, double(market_data_->bid[0].price), double(market_data_->ask[0].price), -volume, profit_px);
}

bool losswin_handler_t::handle_base_order(const order_result_t& result, order_result_t& local_result)
{
    auto local_id = result.local_id();
    auto last_it = records_.by_rid().find(local_id);
    auto& last_record = *last_it;
    auto& last_result = last_record.result;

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

    records_.by_rid().modify(last_it, [&local_result](record_t & r) { r.result = local_result; });
    return ret;
}

bool losswin_handler_t::is_order_done(uint64_t local_id)
{
    auto& record = *records_.by_lid().find(local_id);
    if (!record.result.done())
    {
        return false;
    }

    for (auto& id : record.related_ids)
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
    auto& record = *records_.by_lid().find(local_id);
    order_stat_t new_stat;
    PLOUTUS_LOGI("{} [order removed]", tag_);
    log_order(local_id, new_stat);
    removed_orders_[local_id] = new_stat;

    for (auto& id : record.related_ids)
    {
        profits_.erase(id);
        flats_.erase(id);
    }

    records_.by_lid().erase(local_id);
}

int64_t losswin_handler_t::calc_order_position(uint64_t local_id)
{
    auto& record = *records_.by_lid().find(local_id);
    int64_t position = record.result.filled_volume();
    for (auto& id : record.related_ids)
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

void losswin_handler_t::place_flat(const record_t& base, int64_t volume)
{
    new_record_ = record_t{};
    new_record_.lid = base.lid;
    new_record_.is_stopped = true;
    new_record_.is_profit = false;
    new_record_.related_ids.push_back(base.lid);
    new_record_.volume = volume;
    uint64_t timestamp = market_data_->timestamps.exchange;
    order_handler_->smart_market_order(timestamp, volume);
}

void losswin_handler_t::place_terminate()
{
    assert(term_ticks_);
    new_record_ = record_t{};
    new_record_.is_term = true;
    uint64_t timestamp = market_data_->timestamps.exchange;

    if (term_ticks_ == 1)
    {
        if (term_flat_)
        {
            order_handler_->smart_market_order(timestamp, term_flat_);
            PLOUTUS_LOGI("{} {} place all term: {}, ticks {}", tag_, nano_to_string(timestamp), term_flat_, term_ticks_);
            term_flat_ = 0;
        }
    }
    else
    {
        int64_t volume = term_flat_ / static_cast<int64_t>(term_ticks_.load());
        term_flat_ -= volume;
        PLOUTUS_LOGI("{} {} place term: {}, remain term {}, ticks {}", tag_, nano_to_string(timestamp), volume, term_flat_, term_ticks_);
        --term_ticks_;
        double price = volume > 0 ? market_data_->ask[0].price : market_data_->bid[0].price;
        if (volume)
        {
            order_handler_->place_limit_order(timestamp, volume, price, place_order_t::IOC);
        }
    }
}

void losswin_handler_t::check_and_flat_order(uint64_t local_id)
{
    if (is_order_done(local_id))
    {
        auto& record = *records_.by_lid().find(local_id);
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
            PLOUTUS_LOGI("{} {} term flat: {} after + {}", tag_, nano_to_string(market_data_->timestamps.exchange), term_flat_, flat_volume);
        }
        else
        {
            to_flats_[local_id] = flat_volume;
        }
    }
}

static bool is_risk_control_reject(const order_result_t& result)
{
    if (result.status() != order_result_t::REJECT || !result.done())
    {
        return false;
    }

    switch (result.reason())
    {
        case order_result_t::SELF_TRADE:
        case order_result_t::EXCEED_MARGIN:
        case order_result_t::EXCEED_MAX_POS:
        case order_result_t::EXCEED_PRICE_LIMIT:
            return true;
        default:
            return false;
    }
}

bool losswin_handler_t::handle_result(const order_result_t& result, order_result_t& local_result)
{
    if (result.status() == order_result_t::NEW)
    {
        handle_new_order(result);
        return false;
    }

    if (is_risk_control_reject(result))
    {
        handle_new_order(result);
        return false;
    }

    auto local_id = result.local_id();
    uint64_t timestamp = market_data_->timestamps.exchange;
    std::unique_lock<std::mutex> lock(mutex_);
    bool base_order = false;
    if (records_.by_rid().find(local_id) != records_.by_rid().end())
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
        auto& profit = profits_[local_id];
        auto volume = result.filled_volume() - profit.result.filled_volume();
        auto remain = result.remain_volume();
        if (volume != 0)
        {
            PLOUTUS_LOGW("{} [profit_order] {} {} {}/{} FILLED {} remain {}",
                tag_, nano_to_string(timestamp), contract_, double(market_data_->bid[0].price), double(market_data_->ask[0].price), volume, remain);
        }
        profit.result = result;
        local_id = profit.related_ids[0];
    }
    else if (flats_.find(local_id) != flats_.end())
    {
        auto& flat = flats_[local_id];
        flat.result = result;
        local_id = flat.related_ids[0];
    }
    else if (terms_.find(local_id) != terms_.end())
    {
        if (result.done())
        {
            term_flat_ += result.cancel_volume();
            PLOUTUS_LOGI("{} {} term_flat_ {} after - cancel: {}", tag_, nano_to_string(timestamp), term_flat_, result.cancel_volume());
            terms_.erase(local_id);
            if (result.filled_volume() != 0)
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

void losswin_handler_t::recv(const msg_t& msg)
{
    if (msg.type == msg_t::ACK_MKT)
    {
        market_data_ = static_cast<ploutus::signal::market_data_t*>(msg.buf);
        PLOUTUS_LOGI("{} ACK_MKT {}", tag_, market_data_->contract);
        order_handler_->recv(msg);
        return;
    }
    else if (msg.type == msg_t::PUB_MKT)
    {
        order_handler_->recv(msg);
        std::unique_lock<std::mutex> lock(mutex_);
        handle_market();
        return;
    }

    assert(msg.type == msg_t::ORD_STS);
    order_result_t local_result;
    if (handle_result(*static_cast<const order_result_t*>(msg.buf), local_result))
    {
        msg_t local_message{msg_t::ORD_STS, &local_result};
        chain_recv(local_message);
    }
}

