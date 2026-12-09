/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_handler_t 实现 — 发单/撤单、ORD_STS 回报处理与 position_monitor_ 联动。
 *
 * 实现要点：
 *   - place_limit_order：PLC_ORD → trade_server_t（Ts 分配 local_id，见 TRADE_SERVER.md）
 *   - cancel_limit_order：ABT_ORD，local_id 为策略侧 id，exchange_id 来自 ACCEPT 回报
 *   - recv：ACK_MKT 缓存 market_data_；PUB_MKT 刷新 mid；ORD_STS 分 NEW/ACCEPT/终态三阶段
 *   - only_chain_traded_：与 losswin_handler 共用 order_handler 时由 set_chain(..., false) 关闭
 *
 * 头文件声明见 order_handler_t.h；链路见 regression_t::setup_order_chain。
 */

#include "utils.h"
#include "order_handler_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

#include <cmath>

using namespace ploutus::pricer::strategy;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;

using ploutus::time::nano_to_string;
using ploutus::types::market_data_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::strategy_parser_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;

/** 主构造函数：only_chain_traded_ 默认 true，与 regression 直连链一致。 */
order_handler_t::order_handler_t(
    const std::string& contract, 
    const std::string& strat_name, 
    double ticksize, 
    std::shared_ptr<position_monitor_t> position_monitor, 
    std::shared_ptr<sender_i> trade_server, 
    std::shared_ptr<sender_i> signal_server)
      : ticksize_(ticksize),
        tag_("[order_handler " + strat_name + "]"),
        contract_(contract),
        strat_name_(strat_name),
        signal_server_(signal_server),
        trade_server_(trade_server),
        position_monitor_(position_monitor),
        market_data_(nullptr),
        order_number_(0L),
        cancel_count_(0L),
        only_chain_traded_(true),
        last_order_time_(0L)
{
    PLOUTUS_LOGI("{} [order_handler] find ticksize: {}->{}", tag_, contract, ticksize);
}

/** 策略工厂入口：从 strategy_name 解析 trade_symbol 并新建独立 position_monitor_。 */
order_handler_t::order_handler_t(const std::string& strategy_name, std::shared_ptr<sender_i> trade_server, std::shared_ptr<sender_i> signal_server)
  : order_handler_t(symbol_parser_t::get_contract(strategy_parser_t::get_string_param(strategy_name, "trade_symbol")),        
      strategy_name,
      symbol_parser_t::get_ticksize(strategy_parser_t::get_string_param(strategy_name, "trade_symbol")),
      std::make_shared<position_monitor_t>(symbol_parser_t::get_contract(strategy_parser_t::get_string_param(strategy_name, "trade_symbol"))), trade_server, signal_server)
{
}

order_handler_t::~order_handler_t()
{
}

/** SUB_SYM(is_local=true)：Ss 推送 ACK_MKT/PUB_MKT 至 shared_from_this()->recv。 */
void order_handler_t::subscribe()
{
    std::string symbol = symbol_parser_t::get_symbol(contract_);

    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = { msg_t::SUB_SYM, &sub_mkt };

    auto ss = signal_server_.lock();
    if (!ss)
    {
        PLOUTUS_LOGE("signal_server expired");
        return;
    }
    ss->send(mkt_msg, shared_from_this());
}

/** losswin 模式：行情订阅挂在 losswin_handler 上，ORD_STS 仍先经 order_handler 再 chain。 */
void order_handler_t::subscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor)
{
    std::string symbol = symbol_parser_t::get_symbol(contract_);

    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);

    msg_t mkt_msg = { msg_t::SUB_SYM, &sub_mkt };

    auto ss = signal_server_.lock();
    if (!ss)
    {
        PLOUTUS_LOGE("signal_server expired");
        return;
    }
    ss->send(mkt_msg, receptor);
}

void order_handler_t::unsubscribe()
{
    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_SYM, &uns };

    auto ss = signal_server_.lock();
    if (!ss)
    {
        PLOUTUS_LOGE("signal_server expired");
        return;
    }
    ss->send(msg, shared_from_this());
}

void order_handler_t::unsubscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor)
{
    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_SYM, &uns };

    auto ss = signal_server_.lock();
    if (!ss)
    {
        PLOUTUS_LOGE("signal_server expired");
        return;
    }
    ss->send(msg, receptor);
}

void order_handler_t::set_chain(std::shared_ptr<receptor_i> receptor, bool only_chain_traded)
{
    only_chain_traded_ = only_chain_traded;
    receptor_wchain_i::set_chain(receptor);
}

static std::string _status_name(const order_result_t& result, const std::string& tag)
{
    switch (result.status())
    {
        case order_result_t::CANCEL:
            return "CANCEL";

        case order_result_t::REJECT:
            return "REJECT";

        case order_result_t::FILLED:
            return "FILLED";

        case order_result_t::PARTIAL:
            return "PARTIAL";

        default:
            PLOUTUS_LOGE("{} [UNEXPECTED status] {} done", tag, int(result.status()));
            return "UNKNOWN";
    }
}

/**
 * 统一消息处理入口。
 *
 * ACK_MKT：绑定 market_data_ 指针（Ss 侧缓存，生命周期由 Ss 管理）。
 * AKU_MKT：退订确认，仅日志。
 * PUB_MKT：用 mid 价刷新 position_monitor_ 浮动盈亏。
 * ORD_STS（需已 ACK_MKT）：
 *   · NEW：非终态时 only_chain_traded_==false 转发 losswin
 *   · REJECT：风控/柜台拒单，on_order_rejected 后 chain_recv
 *   · ACCEPT：add_order 写入挂单表（local_id 为 Ts 在 PLC_ORD 时分配的策略 id）
 *   · 终态：done 时 order_number_++、remove_order；按 IOC/GFD 分支 on_trade_done；必 chain_recv
 */
void order_handler_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_MKT:
            market_data_ = static_cast<market_data_t*>(msg.buf);
            PLOUTUS_LOGI("{} ACK_MKT {}", tag_, market_data_->contract);
            return;

        case msg_t::AKU_MKT:
            PLOUTUS_LOGI("{} [unsubscribe market data]", tag_);
            return;

        case msg_t::PUB_MKT:
            if (!market_data_)
            {
                PLOUTUS_LOGE("market data not ready");
                return;
            }
            position_monitor_->on_price_updated(get_mid_px(market_data_));
            position_monitor_->log(tag_ + " [update_trading_status]: ");
            return;

        case msg_t::ORD_STS:
            break;

        default:
            return;
    }

    const auto& result = *static_cast<const order_result_t*>(msg.buf);

    // 去重：key 用 SerializeToString，sig 插入后可 move 掉
    {
        std::string sig;
        result.SerializeToString(&sig);
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        if (!processed_results_.insert(std::move(sig)).second)
        {
            PLOUTUS_LOGW("{} [duplicate ORD_STS ignored] local_id={} status={}",
                tag_, result.local_id(), static_cast<int>(result.status()));
            return;
        }
    }

    switch (result.status())
    {
        case order_result_t::NEW:             on_ord_new(msg, result);             return;
        case order_result_t::REJECT:          on_ord_reject(msg, result);          return;
        case order_result_t::ACCEPT:          on_ord_accept(msg, result);          return;
        case order_result_t::CANCEL_REJECTED: on_ord_cancel_rejected(msg, result); return;
        default:                              on_ord_terminal(msg, result);        return;
    }
}


void order_handler_t::update_price_if_ready()
{
    if (market_data_)
        position_monitor_->on_price_updated(get_mid_px(market_data_));
}

std::string order_handler_t::format_last_md_time() const
{
    return market_data_
        ? nano_to_string(market_data_->timestamps.exchange.load())
        : std::string("no_market_data");
}

void order_handler_t::reset_order_stat(uint64_t local_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (auto it = bid_orders_.find(local_id); it != bid_orders_.end())
    {
        it->second.stat = 0;
        return;
    }
    if (auto ait = ask_orders_.find(local_id); ait != ask_orders_.end())
        ait->second.stat = 0;
}

void order_handler_t::on_ord_new(const msg_t& msg, const order_result_t& result)
{
    if (result.done())
    {
        PLOUTUS_LOGW("{} [order rejected in NEW]: order_num: {} reason: {}, px: {}, qty: {} md time: {}",
            tag_, order_number_, result.reason(), result.target_px(),
            result.target_vo(), format_last_md_time());
        position_monitor_->on_order_rejected(result.target_vo());
        order_number_++;
        update_price_if_ready();
        chain_recv(msg);
    }
    else if (!only_chain_traded_)
    {
        chain_recv(msg);
    }
}

void order_handler_t::on_ord_reject(const msg_t& msg, const order_result_t& result)
{
    PLOUTUS_LOGW("{} [order rejected]: order_num: {} reason: {}, px: {}, qty: {} md time: {}",
        tag_, order_number_, result.reason(), result.target_px(),
        result.target_vo(), format_last_md_time());
    position_monitor_->on_order_rejected(result.target_vo());
    if (result.done())
        order_number_++;
    update_price_if_ready();
    chain_recv(msg);
}

void order_handler_t::on_ord_accept(const msg_t& msg, const order_result_t& result)
{
    const int64_t target_volume =
        result.remain_volume() + result.filled_volume() + result.cancel_volume();
    const char* side = target_volume > 0 ? "BUY" : "SELL";

    PLOUTUS_LOGI("{} [receive order response]: order_num: {} type: {} "
        "symbol: {} side: {} target_px: {} target_qty: {} {} {} {} md timestamp: {}",
        tag_, order_number_, "ACCEPT", result.contract(), side, result.target_px(),
        target_volume, result.remain_volume(), result.filled_volume(),
        result.cancel_volume(), format_last_md_time());

    add_order(result);          // 已经传 const&，全程零 protobuf 拷贝
    if (!only_chain_traded_)
        chain_recv(msg);
}

void order_handler_t::on_ord_cancel_rejected(const msg_t& msg, const order_result_t& result)
{
    PLOUTUS_LOGW("{} [cancel rejected] local_id={} still alive, reset cancel flag",
        tag_, result.local_id());
    reset_order_stat(result.local_id());
    chain_recv(msg);
}

void order_handler_t::on_ord_terminal(const msg_t& msg, const order_result_t& result)
{
    const int64_t target_volume =
        result.remain_volume() + result.filled_volume() + result.cancel_volume();
    const char* side = target_volume > 0 ? "BUY" : "SELL";

    PLOUTUS_LOGI("{} [receive order response]: order_num: {} local_id: {} type: {} symbol: {} side: {} "
        "target_price: {} filled_price: {} target_qty: {} filled_qty: {}@{} cancel_qty: {} remain_qty: {} md_timestamp: {}",
        tag_, order_number_, result.local_id(), _status_name(result, tag_),
        result.contract(), side, result.target_px(), result.avg_filled_px(),
        target_volume, result.filled_volume(), result.avg_filled_px(),
        result.cancel_volume(), result.remain_volume(), format_last_md_time());

    if (result.done())
    {
        order_number_++;
        remove_order(result.local_id());
    }

    switch (result.time_condition())
    {
        case place_order_t::IOC:
            if (result.done())
                position_monitor_->on_trade_done(
                    result.filled_volume(), result.cancel_volume(), result.avg_filled_px());
            break;
        case place_order_t::GFD:
        {
            const double trade_price = result.price();
            const double fill_price = std::isfinite(trade_price) && trade_price > 0.0
                ? trade_price : result.avg_filled_px();
            position_monitor_->on_trade_done(result.volume(), result.cancel(), fill_price);
            break;
        }
        default:
            PLOUTUS_UNREACHABLE("order_handler_t: unexpected time_condition {}",
                static_cast<int>(result.time_condition()));
    }

    update_price_if_ready();
    chain_recv(msg);
}


/** target_volume 正负区分 bid/ask 表；ACCEPT 时 remain_volume 写入 order_info.volume。 */
void order_handler_t::add_order(const order_result_t& result)
{
    auto target_volume = result.remain_volume() + result.filled_volume() + result.cancel_volume();
    order_info_t order_info = {
        result.local_id(),
        result.exchange_id(),
        result.remain_volume(),
        result.target_px(),
        0
    };

    auto& orders = target_volume > 0 ? bid_orders_ : ask_orders_;
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    orders[result.local_id()] = order_info;
}

void order_handler_t::remove_order(uint64_t local_id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (auto node = bid_orders_.extract(local_id); !node.empty())
    {
        PLOUTUS_LOGI("[remove_order]: remove bid {} remain {}", local_id, bid_orders_.size());
    }
    else if (auto node = ask_orders_.extract(local_id); !node.empty())
    {
        PLOUTUS_LOGI("[remove_order]: remove ask {} remain {}", local_id, ask_orders_.size());
    }
    else
    {
        PLOUTUS_LOGE("[remove_order]: CANNOT find local id {}", local_id);
    }
}

void order_handler_t::gfd_limit_order(uint64_t timestamp, int64_t volume, double price)
{
    PLOUTUS_LOGI("[smart_order_gfd]: order_num: {} symbol: {} side: {} target_price: {} target_qty: {} md_timestamp: {} ",
        order_number_, contract_, (volume > 0 ? "BUY" : "SELL"), price, volume, nano_to_string(timestamp));
    place_limit_order(timestamp, volume, price, place_order_t::GFD);
}

/**
 * 单笔撤单：查本地挂单表取 exchange_id，发 ABT_ORD 至 trade_server_。
 * 首次撤单将 order_info.stat 置 -1；已在撤单中则跳过，避免重复 ABT_ORD。
 * Ts 将策略 local_id 反查为 Td local_id 后转发柜台（见 trade_server_t::recv ABT_ORD）。
 */
void order_handler_t::cancel_limit_order(uint64_t local_id)
{
    double price;
    int64_t volume;
    std::string exchange_id;
    bool already_cancelling = false;
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        auto it_bid = bid_orders_.find(local_id);
        if (it_bid != bid_orders_.end())
        {
            price  = it_bid->second.price;
            volume = it_bid->second.volume;
            exchange_id = it_bid->second.exchange_id;
            if (it_bid->second.stat == -1)
            {
                already_cancelling = true;
            }
            else
            {
                it_bid->second.stat = -1;
            }
        }
        else
        {
            auto it_ask = ask_orders_.find(local_id);
            if (it_ask != ask_orders_.end())
            {
                exchange_id = it_ask->second.exchange_id;
                price = it_ask->second.price;
                volume = it_ask->second.volume;
                if (it_ask->second.stat == -1)
                {
                    already_cancelling = true;
                }
                else
                {
                    it_ask->second.stat = -1;
                }
            }
            else
            {
                PLOUTUS_LOGE("[cancel_order]: cannot find local_id {}", local_id);
                return;
            }
        }
    }

    if (already_cancelling)
    {
        PLOUTUS_LOGI("[cancel_order]: local_id {} already cancelling, skip", local_id);
        return;
    }

    PLOUTUS_LOGI("[cancel_order]: local_id {} exchange_id {} contract {} price {} volume {}", local_id, exchange_id, contract_, price, volume);

    ++cancel_count_;
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    trade_server_->send(msg, shared_from_this());
}

std::string order_handler_t::get_tag()
{
    return tag_;
}

std::string order_handler_t::get_strat()
{
    return strat_name_;
}

std::string order_handler_t::get_contract()
{
    return contract_;
}

double order_handler_t::get_ticksize()
{
    return ticksize_;
}

void order_handler_t::log()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    for (auto& it : bid_orders_)
    {
        PLOUTUS_LOGI("[bid_orders]: contract {} local_id {} exchange_id {} price {} volume {} stat {}",
            contract_, it.second.local_id, it.second.exchange_id, it.second.price, it.second.volume, it.second.stat);
    }

    for (auto& it : ask_orders_)
    {
        PLOUTUS_LOGI("[ask_orders]: contract {} local_id {} exchange_id {} price {} volume {} stat {}",
            contract_, it.second.local_id, it.second.exchange_id, it.second.price, it.second.volume, it.second.stat);
    }
}

void order_handler_t::cancel_all_orders()
{
    cancel_all_bids();
    cancel_all_asks();
}

/** 批量撤单：收集 id 后逐笔 cancel_limit_order（由后者置 stat=-1 并发 ABT_ORD；可能重入 mutex）。 */
void order_handler_t::cancel_all_bids()
{
    std::vector<uint64_t> ids;
    {
        std::unique_lock lock(mutex_);
        for (const auto& kv : bid_orders_)
        {
            ids.push_back(kv.first);
        }
    }

    for (auto id : ids)
    {
        cancel_limit_order(id);
    }
}

void order_handler_t::cancel_all_asks()
{
    std::vector<uint64_t> ids;
    {
        std::unique_lock lock(mutex_);
        for (const auto& kv : ask_orders_)
        {
            ids.push_back(kv.first);
        }
    }

    for (auto id : ids)
    {
        cancel_limit_order(id);
    }
}

void order_handler_t::cancel_orders(bool is_bid, bool is_greater, double price)
{
    std::vector<uint64_t> ids;
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        auto& orders = (is_bid ? bid_orders_ : ask_orders_);
        for (auto& it : orders)
        {
            bool condition = is_greater ?
                (std::round(it.second.price / ticksize_) > std::round(price / ticksize_)) :
                (std::round(it.second.price / ticksize_) < std::round(price / ticksize_));

            if (condition)
            {
                ids.push_back(it.first);
            }
        }
    }

    for (auto id : ids)
    {
        cancel_limit_order(id);
    }
}

void order_handler_t::cancel_bid_orders(double best_bid)
{
    cancel_orders(true, true, best_bid);
}

void order_handler_t::cancel_ask_orders(double best_ask)
{
    cancel_orders(false, false, best_ask);
}

bool order_handler_t::has_bid()
{
    return !bid_orders_.empty();
}

bool order_handler_t::has_bid(double bid)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    for (auto& it : bid_orders_)
    {
        if (std::round(it.second.price/ticksize_) >= std::round(bid/ticksize_))
        {
            return true;
        }
    }
    return false;
}

bool order_handler_t::has_ask()
{
    return !ask_orders_.empty();
}

bool order_handler_t::has_order()
{
    return has_ask() || has_bid();
}

bool order_handler_t::has_ask(double ask)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    for (auto& it : ask_orders_)
    {
        if (std::round(it.second.price/ticksize_) <= std::round(ask/ticksize_))
        {
            return true;
        }
    }
    return false;
}

static double _pick_price(int64_t volume, const ploutus::types::market_data_t* md, double ticksize)
{
    // 买：ask1+2tick；卖：bid1-2tick，作为 IOC 限价穿透价
    return volume > 0 ? md->ask[0].price + 2 * ticksize : md->bid[0].price - 2 * ticksize;
}

// buy at ask1 + 2 ticks
// sell at bid1 - 2 ticks
void order_handler_t::smart_market_order(uint64_t timestamp, int64_t volume)
{
    auto adjust_price = _pick_price(volume, market_data_, ticksize_);
    //TODA check max/min 
    PLOUTUS_LOGI("[smart_order_market]: orderNum: {} symbol: {} "
        "side: {} mktPrice: {} adjustPrice: {} tragetQty: {} md_timestamp: {}",
        order_number_, contract_, (volume > 0 ? "BUY" : "SELL"), 
        get_mid_px(market_data_), adjust_price, volume, nano_to_string(timestamp));

    place_limit_order(timestamp, volume, adjust_price, place_order_t::IOC);
}

// IOC 限价：_pick_price → 买 ask1+2tick / 卖 bid1-2tick（与 smart_market 同价，日志 tag 不同）
void order_handler_t::smart_limit_order(uint64_t timestamp, int64_t volume)
{
    auto price = _pick_price(volume, market_data_, ticksize_);
    PLOUTUS_LOGI("[smart_limit_order]: orderNum: {} symbol: {} side: {} targetPrice: {} tragetQty: {} md_timestamp: {}",
        order_number_, contract_, (volume > 0 ? "BUY" : "SELL"), price, volume, nano_to_string(timestamp));

    place_limit_order(timestamp, volume, price, place_order_t::IOC);
}

/**
 * 激进 IOC：若 abs(volume) 超过对手档量或 (bv*bv)/av 启发式，买价+1tick / 卖价-1tick。
 * exec_mode=AGGRESSIVE_LIMIT 时 regression 调用。
 */
void order_handler_t::aggressive_limit_order(uint64_t timestamp, int64_t volume)
{
    auto md = market_data_;
    int bv = md->bid[0].volume;
    int av = md->ask[0].volume;
    double bp = md->bid[0].price;
    double ap = md->ask[0].price;
    bool one_more_tick_sell = (abs(volume) > bv || abs(volume) > (bv * bv) / av);
    bool one_more_tick_buy  = (abs(volume) > av || abs(volume) > (av * av) / bv);
    double adjust_price = (volume > 0) ? ((one_more_tick_buy) ? ap+ticksize_ : ap) : ((one_more_tick_sell) ? bp-ticksize_ : bp);

    PLOUTUS_LOGI("[aggresive_limit_order]: orderNum: {} symbol: {} "
        "side: {} mktPrice: {} adjustPrice: {} tragetQty: {} md_timestamp: {}",
        order_number_, contract_,(volume > 0 ? "BUY" : "SELL"),
        _pick_price(volume, market_data_, ticksize_), adjust_price,
        volume, nano_to_string(timestamp));

    place_limit_order(timestamp, volume, adjust_price, place_order_t::IOC);
}

/**
 * 发单路径：on_order_placed 预扣理论持仓 → 构造 place_order_t → trade_server_->send(PLC_ORD)。
 * TS recv 侧分配 local_id（通常纳秒时间戳），NEW/ACCEPT 回报中带同一 id；本类不在发单前知晓 local_id。
 * 策略账为本地权威：各自按 PLC_ORD / ORD_STS 增量维护，不回头查询 Ts。
 */
void order_handler_t::place_limit_order(uint64_t timestamp, int64_t volume, double price, time_cond_t time_cond)
{
    position_monitor_->on_order_placed(volume, price);
    last_order_time_ = timestamp;
    place_order_t new_order;
    new_order.set_price(price);
    new_order.set_volume(volume);
    new_order.set_contract(contract_);
    new_order.set_timestamp(timestamp);
    new_order.set_time_condition(time_cond);
    new_order.set_market_order(false);

    msg_t msg = { msg_t::PLC_ORD, &new_order };

    PLOUTUS_LOGI("{} send msg=PLC_ORD orderNum={} contract={} volume={} price={} time_condition={}",
        tag_, order_number_, contract_, volume, price, static_cast<int>(time_cond));
    trade_server_->send(msg, shared_from_this());
}
    
uint64_t order_handler_t::get_last_order_time()
{
    return last_order_time_;
}

uint64_t order_handler_t::get_order_number()
{
    return order_number_;
}

uint64_t order_handler_t::get_cancel_count()
{
    return cancel_count_;
}

