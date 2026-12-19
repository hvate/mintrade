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
#include <algorithm>
#include "ploutus/time/utils.h"
#include "ploutus/utils/symbol_parser_t.h"

using namespace ploutus::pricer::strategy;
using ploutus::protobuf::msg_t;
using ploutus::time::nano_to_string;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

losswin_handler_t::losswin_handler_t(std::shared_ptr<order_handler_t> order_handler, double multiplier)
  : local_id_(1),
    order_handler_(order_handler),
    multiplier_(multiplier),
    contract_(order_handler->get_contract()),
    market_data_(nullptr),
    tag_("[losswin_handler:" + order_handler->get_strat() + "]"),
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
    // 按 (order_handler 实例, key) 区分：不同 Ts / 账户下的同名 key 各自独立。
    // losswin 持有 order_handler，所以 losswin 存活期间该指针不会被复用
    static std::mutex _mutex;
    static std::map<std::pair<const order_handler_t*, std::string>, std::weak_ptr<losswin_handler_t>> _key2losswin;
    std::unique_lock<std::mutex> lock(_mutex);

    // 清理已过期的 weak_ptr 条目，防止 map 无限增长
    for (auto it = _key2losswin.begin(); it != _key2losswin.end(); )
    {
        if (it->second.expired())
        {
            it = _key2losswin.erase(it);
        }
        else
        {
            ++it;
        }
    }

    const auto map_key = std::make_pair(static_cast<const order_handler_t*>(order_handler.get()), key);
    if (auto it = _key2losswin.find(map_key); it != _key2losswin.end())
    {
        if (auto losswin = it->second.lock()) return losswin;
    }

    auto losswin = std::make_shared<losswin_handler_t>(order_handler);
    _key2losswin[map_key] = losswin;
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

// TOP/BAR_INTERVAL 等模式：按 adjust[0..4] 分批挂 limit/market bracket，id 写入 order_id。
void losswin_handler_t::place_adjust_orders(uint64_t timestamp, int64_t volume, double target_px, double take_profit, double stop_loss, double ticksize, double (&adjust)[5], std::vector<uint64_t>& order_id, const std::string& tag)
{
    PLOUTUS_LOGD("{} exch_time {} volume {} target_px {} take_profit {} stop_loss {} ticksize {} adjust[0] {}", tag, nano_to_string(timestamp), volume, target_px, take_profit, stop_loss, ticksize, adjust[0]);
    for (uint64_t i = 0; i < 5; i++)
    {
        double adjust_tick = adjust[i];

        if (std::isnan(adjust_tick)) continue;

        double entry_px = target_px;
        //买单（volume > 0）：target_px - adjust_tick * ticksize，即向下偏移 → 越便宜越买
        //卖单（volume < 0）：target_px + adjust_tick * ticksize，即向上偏移 → 越贵越卖
        if (adjust_tick >= 0) entry_px = (volume > 0 ? target_px - adjust_tick * ticksize : target_px + adjust_tick * ticksize);

        double loss_px   = (volume > 0 ? target_px - ticksize * stop_loss : target_px + ticksize * stop_loss);
        double profit_px = (volume > 0 ? target_px + ticksize * take_profit : target_px - ticksize * take_profit);

        uint64_t id;
        //adjust_tick < 0 是一个"标志位"：负数不走价格偏移计算，直接下市价单（place_market_order 走 IOC 逻辑，entry_px 被忽略）。>= 0 才走 GFD 限价单
        if (adjust_tick < 0)
            id = place_market_order(timestamp, volume, profit_px, loss_px);
        else
            id = place_limit_order(timestamp, volume, entry_px, profit_px, loss_px);

        if (id != 0) order_id.push_back(id);
        PLOUTUS_LOGI("{} exch_time {} adjust {} local_id {} {}@{} profit {} loss {}", tag, nano_to_string(timestamp), adjust_tick, id, volume, entry_px, profit_px, loss_px);
    }
}

uint64_t losswin_handler_t::place_market_order(uint64_t timestamp, int64_t volume, double profit_px, double loss_px)
{
    uint64_t lid = 0;
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        if (!market_data_) return 0;
        record_t record;
        record.lid = local_id_++;
        record.is_market = true;
        record.is_profit = false;
        record.is_stopped = false;
        record.volume = volume;
        record.target_px = (volume > 0 ? market_data_->ask[0].price.load() : market_data_->bid[0].price.load());
        record.profit_px = profit_px;
        record.loss_px = loss_px;
        lid = record.lid;
        queue_order(std::move(record), action_t::MARKET, timestamp, volume, 0);
    }

    flush_orders();
    return lid;
}

uint64_t losswin_handler_t::place_limit_order(uint64_t timestamp, int64_t volume, double target_px, double profit_px, double loss_px)
{
    uint64_t lid = 0;
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        record_t record;
        record.lid = local_id_++;
        record.is_market = false;
        record.is_profit = false;
        record.is_stopped = false;
        record.volume = volume;
        record.target_px = target_px;
        record.profit_px = profit_px;
        record.loss_px = loss_px;
        lid = record.lid;
        queue_order(std::move(record), action_t::GFD, timestamp, volume, target_px);
    }

    flush_orders();
    return lid;
}

uint64_t losswin_handler_t::place_win_order(uint64_t timestamp, int64_t volume, double filled_px, double profit_px, double loss_px)
{
    uint64_t lid = 0;
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        record_t base{};
        base.lid = local_id_++;
        base.rid = ~base.lid;
        base.volume = volume;
        base.is_profit = false;
        base.is_stopped = false;
        base.loss_px = loss_px;
        base.profit_px = profit_px;
        base.result.set_done(true);
        base.result.set_local_id(base.lid);
        base.result.set_status(order_result_t::FILLED);
        base.result.set_filled_volume(base.volume);
        base.result.set_avg_filled_px(filled_px);
        records_.insert(base);
        lid = base.lid;
        place_profit(base, -volume);
    }

    flush_orders();
    return lid;
}

uint64_t losswin_handler_t::place_loss_order(uint64_t timestamp, int64_t volume, double filled_px, double loss_px)
{
    uint64_t lid = 0;
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        record_t base{};
        base.lid = local_id_++;
        base.rid = ~base.lid;
        base.profit_px = 0;
        base.volume = volume;
        base.is_profit = false;
        base.is_stopped = true;
        base.loss_px = loss_px;
        base.result.set_done(true);
        base.result.set_local_id(base.lid);
        base.result.set_status(order_result_t::FILLED);
        base.result.set_filled_volume(base.volume);
        base.result.set_avg_filled_px(filled_px);
        records_.insert(base);
        lid = base.lid;
        place_flat(base, -volume);
    }

    flush_orders();
    return lid;
}

void losswin_handler_t::terminate(uint64_t ticks)
{
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        if (!market_data_) return;

        PLOUTUS_LOGW("{} {} {}", tag_, nano_to_string(market_data_->timestamps.exchange), ticks);
        if (!term_ticks_)
        {
            const bool in_flight = !terms_.empty() || std::any_of(pending_orders_.begin(), pending_orders_.end(),
                [](const auto& item) { return item.second.is_term; });
            if (!in_flight)
            {
                term_retries_left_ = max_term_retries;
                term_ticks_ = ticks ? ticks : 1;
            }
        }

        for (auto& [logical_id, pending] : pending_orders_)
        {
            if (pending.is_term || pending.is_flat) continue;
            pending.cancel_on_report = true;
            pending.terminating = true;
        }

        // stop_order_nolock 可能删除记录，先拷出组号。
        std::vector<uint64_t> lids;
        for (const auto& record : records_)
        {
            lids.push_back(record.second.lid);
        }

        for (auto lid : lids)
        {
            records_.modify_lid(lid, [](record_t& r) { r.terminating = true; });
            stop_order_nolock(lid);
        }
    }

    flush_orders();
}

void losswin_handler_t::stop_order(uint64_t local_id)
{
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        stop_order_nolock(local_id);
    }

    flush_orders();
}

void losswin_handler_t::stop_order_nolock(uint64_t local_id)
{
    // 只撤主单和止盈腿，平仓与汇总终止委托继续执行。
    for (auto& [logical_id, pending] : pending_orders_)
    {
        if (pending.lid == local_id && !pending.is_term && !pending.is_flat)
        {
            pending.cancel_on_report = true;
        }
    }

    const record_t* record = records_.find_lid(local_id);
    if (!record) return;

    if (to_places_.find(local_id) != to_places_.end())
    {
        to_places_.erase(local_id);
        records_.erase_by_lid(local_id);
        return;
    }

    if (record->is_stopped) return;

    to_profits_.erase(local_id);
    // NEW 只分配了编号，order_handler 要到 ACCEPT / PARTIAL 才能撤。
    const auto stop_live = [this](record_t& leg)
    {
        if (leg.result.done()) return;
        if (leg.result.status() == order_result_t::NEW)
            leg.cancel_on_report = true;
        else
            queue_cancel(leg.rid);
    };
    records_.modify_lid(local_id, [&](record_t& r)
    {
        r.is_stopped = true;
        stop_live(r);
    });

    for (auto id : record->related_ids)
    {
        auto profit = profits_.find(id);
        if (profit != profits_.end()) stop_live(profit->second);
    }
    
    // 撤销尚待补发的止盈单后，可能已无回报会再次触发平仓检查。
    check_and_flat_order(local_id);
}

void losswin_handler_t::restore_term_volume(int64_t volume)
{
    if (!volume) return;

    term_flat_ += volume;

    if (term_ticks_ || !term_flat_) return;

    if (!term_retries_left_)
    {
        PLOUTUS_LOGE(
            "{} termination incomplete, check remaining volume={}",
            tag_, term_flat_);

        return;
    }

    --term_retries_left_;
    term_ticks_ = 1;
}

void losswin_handler_t::log_summary(const std::vector<uint64_t>& base_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (!market_data_) return;

    const auto md = market_data_->snapshot();
    double bid = md.bid[0].price;
    double ask = md.ask[0].price;

    int64_t flat_vol = 0;
    int64_t target_vol = 0;
    int64_t profit_vol = 0;
    double flat_turnover = 0.0;
    double target_turnover = 0.0;
    double profit_turnover = 0.0;
    PLOUTUS_LOGI("{}[summary_start] {} {}/{}", tag_, contract_, bid, ask);

    for (auto& id : base_id)
    {
        // 已移除的订单跳过
        if (removed_orders_.find(id) != removed_orders_.end()) continue;
        order_stat_t new_stat{};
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

    int64_t vol = target_vol + profit_vol + flat_vol;
    double  pnl = -(target_turnover + profit_turnover + flat_turnover);
    double flat_px = (flat_vol != 0 ? flat_turnover/flat_vol : NAN);
    double target_px = (target_vol != 0 ? target_turnover / target_vol : NAN);
    double profit_px = (profit_vol != 0 ? profit_turnover / profit_vol : NAN);

    if (vol != 0) pnl += vol * (bid + ask)/2;
    pnl = pnl * multiplier_;
    PLOUTUS_LOGI("{}[summary_end] {} {}/{} target {}@{} profit {}@{} flat {}@{} pnl {}", tag_, contract_, bid, ask, target_vol, target_px, profit_vol, profit_px, flat_vol, flat_px,  pnl);
}

void losswin_handler_t::log_order(uint64_t local_id, order_stat_t& stat)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    stat = {};
    if (auto it = removed_orders_.find(local_id); it != removed_orders_.end())
    {
        stat = it->second;
        return;
    }

    const record_t* record = records_.find_lid(local_id);
    if (!record)
    {
        PLOUTUS_LOGW("[losswin_handler] log_order: local_id {} not found", local_id);
        return;
    }

    const auto& result = record->result;
    PLOUTUS_LOGI("{} {} [target_order] px {}/{} f/c/r {}/{}/{}", tag_,  contract_, result.target_px(), 
        result.avg_filled_px(), result.filled_volume(), result.cancel_volume(), result.remain_volume());

    stat.flat_px = 0;
    stat.flat_qty = 0;
    stat.profit_qty = 0;
    stat.profit_px = record->profit_px;
    stat.target_px = result.avg_filled_px();
    stat.target_qty = result.filled_volume();

    double flat_turnover = 0.0;
    for (auto& id : record->related_ids)
    {
        if (profits_.find(id) != profits_.end())
        {
            auto& r = profits_[id].result;
            PLOUTUS_LOGI("{} {} [profit_order] px {}/{} f/c/r {}/{}/{}", tag_, contract_, r.target_px(), r.avg_filled_px(), r.filled_volume(), r.cancel_volume(), r.remain_volume());
            stat.profit_qty += r.filled_volume();
        }
        else if (flats_.find(id) != flats_.end())
        {
            auto& r = flats_[id].result;
            PLOUTUS_LOGI("{} {} [flaten_order] px {}/{} f/c/r {}/{}/{}", tag_, contract_, r.target_px(), r.avg_filled_px(), r.filled_volume(), r.cancel_volume(), r.remain_volume());
            stat.flat_qty += r.filled_volume();
            flat_turnover += r.filled_volume() * r.avg_filled_px();
        }
    }

    if (stat.flat_qty != 0) stat.flat_px = flat_turnover / stat.flat_qty;
}

void losswin_handler_t::handle_market()
{
    if (!market_data_)
        return;

    // 共享行情在 md 线程里逐字段改写；本轮止盈止损判断、市价单定价和日志都用同一份快照
    const auto md = market_data_->snapshot();
    double bid    = md.bid[0].price;
    double ask    = md.ask[0].price;
    double price  = (bid + ask) / 2;
    uint64_t timestamp = md.timestamps.exchange;

    // 1. 分批终止，先取出已经确认的待平量。
    if (term_ticks_)
    {
        std::unordered_map<uint64_t, int64_t> flats;
        to_flats_.swap(flats);
        for (auto& it : flats)
        {
            auto local_id = it.first;
            auto flat_volume = it.second;
            term_flat_ += flat_volume;
            PLOUTUS_LOGI("[losswin_handler] term_flat_ {} after + to_flat {}", term_flat_, flat_volume);
            remove_order(local_id);
        }

        place_terminate();
        return;
    }
    
    // 2. 止损只检查主单。
    std::set<uint64_t> to_stops{};
    for (const auto& kv : records_)
    {
        const auto& record = kv.second;
        if (record.is_stopped) continue;

        if ((record.volume > 0 && price <= record.loss_px) || (record.volume < 0 && price >= record.loss_px)) to_stops.insert(record.lid);
    }

    for (auto& [logical_id, pending] : pending_orders_)
    {
        if (pending.is_profit || pending.is_flat || pending.is_term || pending.cancel_on_report) continue;
        if ((pending.volume > 0 && price <= pending.loss_px) || (pending.volume < 0 && price >= pending.loss_px))
        {
            pending.cancel_on_report = true;
        }
    }

    for (auto& lid: to_stops)
    {
        stop_order_nolock(lid);
    }
    
    // 3. 处理 to_places_：被自成交拒掉的主单原样重下，沿用原 lid（调用方手里的 id 不变）
    std::set<uint64_t> places{};
    to_places_.swap(places);

    for (auto local_id : places)
    {
        const record_t* it = records_.find_lid(local_id);
        if (!it)
        {
            PLOUTUS_LOGE("{} local_id {} not found in records_", tag_, local_id);
            continue;
        }

        record_t record = *it;
        // 原单已拒绝，等待新单确认期间只在 pending_orders_ 跟踪。
        records_.erase_by_lid(local_id);
        const int64_t volume = record.volume;
        if (record.is_market) record.target_px = (volume > 0 ? ask : bid);
        const auto kind = record.is_market ? action_t::MARKET : action_t::GFD;
        const double target_px = record.target_px;
        queue_order(std::move(record), kind, timestamp, volume, target_px);
    }

    // 4. 处理 to_profits_（补止盈）
    std::unordered_map<uint64_t, int64_t> profits{};
    to_profits_.swap(profits);

    for (auto& it : profits)
    {
        auto local_id = it.first;
        auto volume = it.second;
        const record_t* record = records_.find_lid(local_id);
        if (!record)
        {
            PLOUTUS_LOGE("{} local_id {} not found for profit", tag_, local_id);
            continue;
        }
        // place_profit 内部会创建新订单并关联到 record
        place_profit(*record, volume);
    }
    
    // 5. 处理 to_flats_（补平仓）
    std::unordered_map<uint64_t, int64_t> flats{};
    to_flats_.swap(flats);

    for (auto& it : flats)
    {
        auto local_id = it.first;
        auto flat_volume = it.second;
        const record_t* record = records_.find_lid(local_id);
        if (!record)
        {
            PLOUTUS_LOGE("{} local_id {} not found for flat", tag_, local_id);
            continue;
        }

        // place_flat 内部会创建新订单并关联到 record
        place_flat(*record, flat_volume);
        PLOUTUS_LOGI("{} {} {}/{} id {} FLAT volume {}", tag_, nano_to_string(timestamp), bid, ask, local_id, flat_volume);
    }
}

// 先取号登记 pending 再入 outbox：发单时同步回调进来的回报也能按号找到它
void losswin_handler_t::queue_order(record_t record, action_t::kind_t kind, uint64_t timestamp, int64_t volume, double price)
{
    action_t action;
    action.kind = kind;
    action.price = price;
    action.volume = volume;
    action.timestamp = timestamp;
    action.logical_id = order_handler_->new_logical_id();
    pending_orders_.emplace(action.logical_id, std::move(record));
    outbox_.push_back(action);
}

void losswin_handler_t::queue_cancel(uint64_t order_id)
{
    action_t action;
    action.kind = action_t::CANCEL;
    action.order_id = order_id;
    outbox_.push_back(action);
}

void losswin_handler_t::flush_orders()
{
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        if (flushing_) return;  // 别的线程（或本线程外层的 flush，发单时同步回调进来）正在发，由它按序发完

        flushing_ = true;
    }

    for (;;)
    {
        action_t action;
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            if (outbox_.empty())
            {
                flushing_ = false;
                return;
            }

            action = outbox_.front();
            outbox_.pop_front();
        }

        bool sent = true;
        try
        {
            switch (action.kind)
            {
                case action_t::CANCEL:
                    order_handler_->cancel_limit_order(action.order_id);
                    break;

                case action_t::MARKET:
                    sent = order_handler_->smart_market_order(action.timestamp, action.volume, action.logical_id);
                    break;

                case action_t::GFD:
                    sent = order_handler_->gfd_limit_order(action.timestamp, action.volume, action.price, action.logical_id);
                    break;

                case action_t::IOC:
                    sent = order_handler_->place_limit_order(action.timestamp, action.volume, action.price, place_order_t::IOC, action.logical_id);
                    break;

                default:
                    break;
            }
        }
        catch (...)
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            flushing_ = false;
            throw;
        }

        if (!sent)
        {
            // order_handler 没发出去（关停、重启认领未完成、柜台未登录）：不会有回报，pending 留着就永远绑不上
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            auto it = pending_orders_.find(action.logical_id);
            if (it == pending_orders_.end()) continue;
            const auto record = std::move(it->second);
            pending_orders_.erase(it);
            if (record.is_term)
            {
                restore_term_volume(record.volume);
            }
            else if (record.is_flat || record.is_profit)
            {
                const auto* base = records_.find_lid(record.lid);
                if (base && record.is_profit && !base->is_stopped)
                    to_profits_[record.lid] += record.volume;
                else if (base)
                    check_and_flat_order(record.lid);
            }
            PLOUTUS_LOGW("{} order not sent logical_id={} volume={}", tag_, action.logical_id, action.volume);
        }
    }
}

// 按回报里的 logical_id 找登记的单；回报不带号（发单方没回传）时退回取最早登记的那张
void losswin_handler_t::handle_new_order(const order_result_t& result)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);

    auto it = pending_orders_.end();
    if (result.logical_id() > 0)
    {
        it = pending_orders_.find(result.logical_id());
    }
    else if (!pending_orders_.empty())
    {
        it = pending_orders_.begin();
        if (!logical_id_missing_logged_)
        {
            logical_id_missing_logged_ = true;
            PLOUTUS_LOGW("{} report without logical_id local_id={}, bind pending orders by send order", tag_, result.local_id());
        }
    }

    if (it == pending_orders_.end())
    {
        PLOUTUS_LOGE("{} no pending order for local_id={} logical_id={}", tag_, result.local_id(), result.logical_id());
        return;
    }

    record_t record = std::move(it->second);
    pending_orders_.erase(it);

    record.rid = result.local_id();
    record.result = result;

    if (result.done() && result.reason() == order_result_t::SELF_TRADE && !result.filled_volume())
    {
        if (record.is_term)
        {
            restore_term_volume(record.volume);
        }
        else if (record.is_flat || record.cancel_on_report)
        {
            if (records_.find_lid(record.lid)) check_and_flat_order(record.lid);
        }
        else if (record.is_profit)
        {
            to_profits_[record.lid] += record.volume;
        }
        else
        {
            to_places_.insert(record.lid);
            records_.insert(std::move(record));
        }
        return;
    }

    if (record.is_term)
    {
        terms_[record.rid] = std::move(record);
    }
    else if (record.is_profit || record.is_flat)
    {
        records_.modify_lid(record.lid, [rid = record.rid](record_t& r) { r.related_ids.push_back(rid); });
        auto& legs = record.is_profit ? profits_ : flats_;
        legs[record.rid] = std::move(record);
    }
    else
    {
        record.is_stopped = record.cancel_on_report;
        records_.insert(std::move(record));
    }
}

void losswin_handler_t::place_profit(const record_t& base, int64_t volume)
{
    if (!market_data_)
        return;

    std::unique_lock<std::recursive_mutex> lock(mutex_);
    const double profit_px = base.profit_px;
    const uint64_t timestamp = market_data_->timestamps.exchange;
    record_t record;
    record.lid = base.lid;  // 子腿归属主单，沿用主单 lid
    record.volume = volume;
    record.is_profit = true;
    record.is_stopped = false;
    record.profit_px = profit_px;
    queue_order(std::move(record), action_t::GFD, timestamp, volume, profit_px);

    PLOUTUS_LOGW("{}[place_profit] {} {} {}/{} FILLED {} profit_px {}",
        tag_, nano_to_string(timestamp), contract_, double(market_data_->bid[0].price), double(market_data_->ask[0].price), -volume, profit_px);
}

bool losswin_handler_t::handle_base_order(const order_result_t& result, order_result_t& local_result)
{
    auto local_id = result.local_id();
    const record_t* last_record = records_.find_rid(local_id);
    if (!last_record)
    {
        PLOUTUS_LOGE("{} rid {} not found in records_", tag_, local_id);
        return false;
    }

    local_result = result;
    local_result.set_local_id(last_record->lid);
    auto volume = result.filled_volume() - last_record->result.filled_volume();
    records_.modify_rid(local_id, [&](record_t& r)
    {
        if (r.cancel_on_report && !result.done()) queue_cancel(r.rid);
        r.cancel_on_report = false;
        r.result = local_result;
    });

    bool ret = false;
    if (volume && !last_record->is_stopped)
    {
        place_profit(*last_record, -volume);
        ret = true;
    }

    return ret;
}

bool losswin_handler_t::is_order_done(uint64_t local_id)
{
    const record_t* record = records_.find_lid(local_id);
    if (!record)
    {
        PLOUTUS_LOGW("[losswin_handler] local_id {} not found", local_id);
        return false;
    }

    if (!record->result.done() || to_profits_.count(local_id) || to_places_.count(local_id)) return false;

    // pending 子腿阻塞"组完成"
    for (const auto& [logical_id, pending] : pending_orders_)
    {
        if (pending.lid == local_id) return false;
    }

    for (auto& id : record->related_ids)
    {
        auto profit_it = profits_.find(id);
        auto flat_it = flats_.find(id);
        if (profit_it != profits_.end())
        {
            if (!profit_it->second.result.done()) return false;
        }
        else if (flat_it != flats_.end())
        {
            if (!flat_it->second.result.done()) return false;
        }
    }
    return true;
}

void losswin_handler_t::remove_order(uint64_t local_id)
{
    const record_t* record = records_.find_lid(local_id);
    if (!record)
    {
        PLOUTUS_LOGW("[losswin_handler] local_id {} not found", local_id);
        return;
    }
    PLOUTUS_LOGI("{} order_removed", tag_);

    order_stat_t new_stat;
    log_order(local_id, new_stat);
    removed_orders_[local_id] = new_stat;

    for (auto id : record->related_ids)
    {
        profits_.erase(id);
        flats_.erase(id);
    }

    records_.erase_by_lid(local_id);
    to_profits_.erase(local_id);
    to_flats_.erase(local_id);
}

int64_t losswin_handler_t::calc_order_position(uint64_t local_id)
{
    const record_t* record = records_.find_lid(local_id);
    if (!record) return 0;

    int64_t position = record->result.filled_volume();
    for (auto& id : record->related_ids)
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
    if (!market_data_)
        return;
    
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    const uint64_t timestamp = market_data_->timestamps.exchange;
    record_t record;
    record.lid = base.lid;  // 子腿归属主单，沿用主单 lid
    record.volume = volume;
    record.is_flat = true;
    queue_order(std::move(record), action_t::MARKET, timestamp, volume, 0);
}

void losswin_handler_t::place_terminate()
{
    if (!market_data_)
        return;

    std::unique_lock<std::recursive_mutex> lock(mutex_);
    const auto md = market_data_->snapshot();
    uint64_t timestamp = md.timestamps.exchange;
    if (term_ticks_ == 1)
    {
        if (term_flat_)
        {
            record_t record;
            record.is_term = true;
            record.is_market = true;
            record.volume = term_flat_;
            queue_order(std::move(record), action_t::MARKET, timestamp, term_flat_, 0);
            PLOUTUS_LOGI("{} {} place all term={}, ticks {}", tag_, nano_to_string(timestamp), term_flat_, term_ticks_);
            term_flat_ = 0;
        }
         // 最后一个 tick 处理完必须归零，否则 handle_market 开头 if (term_ticks_) 永远进 terminate 分支，
         // 止损判断 / to_places_ / to_profits_ / to_flats_ 全部跳过，正常流程永久停摆
        term_ticks_ = 0;
    }
    else
    {
        const int64_t volume = term_ticks_ > static_cast<uint64_t>(INT64_MAX)
            ? 0 : term_flat_ / static_cast<int64_t>(term_ticks_);
        term_flat_ -= volume;
        PLOUTUS_LOGI("{} {} place term={}, remain term {}, ticks {}", tag_, nano_to_string(timestamp), volume, term_flat_, term_ticks_);
        --term_ticks_;
        double price = volume > 0 ? md.ask[0].price : md.bid[0].price;
        if (volume)
        {
            record_t record;
            record.is_term = true;
            record.is_market = true;
            record.volume = volume;
            queue_order(std::move(record), action_t::IOC, timestamp, volume, price);
        }
    }
}

void losswin_handler_t::check_and_flat_order(uint64_t local_id)
{
    if (is_order_done(local_id))
    {
        const record_t* record = records_.find_lid(local_id);
        if (!record) return;

        const auto flat_volume = -calc_order_position(local_id);
        if (flat_volume == 0)
        {
            remove_order(local_id);
            return;
        }

        // 止盈被拒或被撤后仍有持仓，保留止损跟踪。
        if (!record->is_stopped) return;
        if (record->terminating || term_ticks_)
        {
            // 首次确认的净仓不是补发，不消耗重试次数。
            if (!term_ticks_ && term_flat_ && !term_retries_left_)
            {
                PLOUTUS_LOGE("{} retry budget exhausted, reconcile remaining={} and new flat={}",
                    tag_, term_flat_, flat_volume);
            }
            else if (!term_ticks_)
            {
                term_ticks_ = 1;
            }
            remove_order(local_id);
            term_flat_ += flat_volume;
            PLOUTUS_LOGI("{} {} term flat={} after + {}", tag_, nano_to_string(market_data_->timestamps.exchange), term_flat_, flat_volume);
        }
        else
        {
            to_flats_[local_id] = flat_volume;
        }
    }
}

// Ts 不向策略转发 Td 的 NEW，策略收到的第一条回报可能已是 ACCEPT/成交。
// 单号还不认识且这条回报对得上一张待确认的下单时，用它绑定，累计量从零算起，
// 后续 handle_base_order 才能按差额补止盈。
void losswin_handler_t::bind_if_first_report(const order_result_t& result)
{
    const auto rid = result.local_id();
    const bool has_pending = result.logical_id() > 0 ? pending_orders_.count(result.logical_id()) != 0 : !pending_orders_.empty();
    if (!has_pending
        || records_.find_rid(rid) || profits_.count(rid) || flats_.count(rid) || terms_.count(rid))
    {
        return;
    }

    order_result_t bind = result;
    bind.set_status(order_result_t::NEW);
    bind.set_done(false);
    bind.set_filled_volume(0);
    bind.set_cancel_volume(0);
    bind.set_avg_filled_px(0.0);
    bind.set_remain_volume(result.target_vo());
    handle_new_order(bind);
}

bool losswin_handler_t::handle_result(const order_result_t& result, order_result_t& local_result)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (!market_data_) return false;

    auto local_id = result.local_id();
    const uint64_t timestamp = market_data_->timestamps.exchange;

    // 无对应委托的撤单拒绝不能用来绑定新单，也不能覆盖累计成交量。
    if (result.status() == order_result_t::CANCEL_REJECTED
        || (result.status() == order_result_t::REJECT && !result.target_vo() && result.logical_id() <= 0))
        return false;

    const bool self_reject = result.done() && result.reason() == order_result_t::SELF_TRADE
        && !result.filled_volume() && (result.status() == order_result_t::REJECT || result.status() == order_result_t::NEW);
    if (self_reject && result.logical_id() > 0 && pending_orders_.count(result.logical_id()))
    {
        handle_new_order(result);
        return false;
    }

    bind_if_first_report(result);
    if (result.status() == order_result_t::NEW && !result.done()) return false;

    bool base_order = false;
    if (records_.find_rid(local_id))
    {
        if (handle_base_order(result, local_result)) return true;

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
            PLOUTUS_LOGW("{}[profit_order] {} {} {}/{} FILLED {} remain {}",
                tag_, nano_to_string(timestamp), contract_, double(market_data_->bid[0].price), double(market_data_->ask[0].price), volume, remain);
        }
        if (profit.cancel_on_report && !result.done()) queue_cancel(profit.rid);
        profit.cancel_on_report = false;
        profit.result = result;
        local_id = profit.lid;
    }
    else if (flats_.find(local_id) != flats_.end())
    {
        auto& flat = flats_[local_id];
        flat.result = result;
        local_id = flat.lid;
    }
    else if (auto it = terms_.find(local_id); it != terms_.end())
    {
        const auto& term = it->second;
        const int64_t requested = term.volume;
        const int64_t previous = term.result.filled_volume();
        const int64_t filled = result.filled_volume();
        if ((requested > 0 && (filled < previous || filled > requested))
            || (requested < 0 && (filled > previous || filled < requested))
            || (result.target_vo() && result.target_vo() != requested)
            || (result.status() == order_result_t::FILLED && filled != requested)
            || (result.done() && result.cancel_volume() && result.cancel_volume() != requested - filled))
        {
            PLOUTUS_LOGE("{} inconsistent term report rid={} requested={} previous={} filled={}, reconcile before retry",
                tag_, local_id, requested, previous, filled);
            return false;
        }
        if (!result.done())
        {
            it->second.result = result;
            return false;
        }
        // 本地拒单可能没有 cancel_volume。用原委托量减累计成交量，保留买卖方向。
        terms_.erase(it);
        restore_term_volume(requested - filled);
        if (result.filled_volume() != 0)
        {
            term_vol_ += result.filled_volume();
            term_turnover_ += result.avg_filled_px()*result.filled_volume();
        }
        return false;
    }
    else
    {
        // 陌生或重复终态的报单号可能与另一组的组号相同。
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
    switch (msg.type)
    {
        case msg_t::PUB_MKT:
        {
            order_handler_->recv(msg);
            {
                std::unique_lock<std::recursive_mutex> lock(mutex_);
                handle_market();
            }

            flush_orders();
        } 
        break;

        case msg_t::ACK_MKT:
        {
            {
                std::unique_lock<std::recursive_mutex> lock(mutex_);
                market_data_ = static_cast<ploutus::types::market_data_t*>(msg.buf);
                if (!market_data_) return;
                PLOUTUS_LOGI("{} ACK_MKT {}", tag_, market_data_->contract);
            }
            order_handler_->recv(msg);
        }
        break;

        case msg_t::ORD_STS:
        {
            order_result_t local_result;
            const bool chain = handle_result(*static_cast<const order_result_t*>(msg.buf), local_result);
            flush_orders();   // 成交触发的止盈 / 平仓单，放锁后先发出，再转发回报
            if (chain)
            {
                msg_t local_message = { msg_t::ORD_STS, &local_result };
                chain_recv(local_message);
            }
        }
        break;

        default:
            PLOUTUS_LOGD("[losswin_handler] msg.type {}", msg.type);
            break;
    }
}

