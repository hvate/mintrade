/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_console_t（Tcon）实现 — 交互式/脚本化交易控制台。
 *
 * 链路（Ss+Td）：add_contract → SUB_SYM → ACK_MKT/PUB_MKT → order_handler / losswin 发单 → Ts → Td。
 * 链路（仅 Td）：place_order / cancel_order 直连 Ts。
 * flat/change：QUE_ORD(POS) → POS_STS → flat_contract → PUB_MKT → place_losswin_loss_order。
 */

#include "td_console_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <thread>
#include <vector>
#include <cassert>
#include <algorithm>

using namespace ploutus::exchange;

using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::signal::signal_server_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::market_data_t;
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
    void copy_signal_md(const ploutus::signal::market_data_t& src, ploutus::signal::market_data_t& dst)
    {
        dst.contract = src.contract;
        dst.timestamps.exchange = src.timestamps.exchange.load();
        dst.timestamps.dataserver = src.timestamps.dataserver.load();
        dst.lastprice = src.lastprice.load();
        dst.volume = src.volume.load();
        dst.turnover = src.turnover.load();
        dst.openinterest = src.openinterest.load();
        for (int i = 0; i < 16; ++i)
        {
            dst.bid[i].price = src.bid[i].price.load();
            dst.bid[i].volume = src.bid[i].volume.load();
            dst.ask[i].price = src.ask[i].price.load();
            dst.ask[i].volume = src.ask[i].volume.load();
        }
        dst.max_price = src.max_price.load();
        dst.min_price = src.min_price.load();
        dst.open_price = src.open_price.load();
        dst.lowest_price = src.lowest_price.load();
        dst.highest_price = src.highest_price.load();
        dst.is_accept = src.is_accept;
    }

    void update_signal_md_from_pb(ploutus::signal::market_data_t& dst, const market_data_t& src)
    {
        dst.volume = src.volume();
        dst.turnover = src.turnover();
        dst.lastprice = src.lastprice();
        dst.openinterest = src.openinterest();
        dst.timestamps.exchange = src.timestamps().exchange();
        dst.timestamps.dataserver = src.timestamps().dataserver();

        if (src.bid_size() > 0)
        {
            dst.bid[0].price = src.bid(0).price();
            dst.bid[0].volume = src.bid(0).volume();
        }

        if (src.ask_size() > 0)
        {
            dst.ask[0].price = src.ask(0).price();
            dst.ask[0].volume = src.ask(0).volume();
        }

        if (src.has_max_price())
        {
            dst.max_price = src.max_price();
        }

        if (src.has_min_price())
        {
            dst.min_price = src.min_price();
        }

        if (src.has_lowest_price())
        {
            dst.lowest_price = src.lowest_price();
        }

        if (src.has_highest_price())
        {
            dst.highest_price = src.highest_price();
        }

        if (src.has_open_price())
        {
            dst.open_price = src.open_price();
        }
    }
} // namespace

td_console_t::td_console_t(std::shared_ptr<i::sender_i> td)
    : td_(td)
{
    assert(td_);
}

std::shared_ptr<td_console_t> td_console_t::new_console(std::shared_ptr<sender_i> trader)
{
    return std::shared_ptr<td_console_t>(new td_console_t(std::move(trader)));
}

td_console_t::td_console_t(std::shared_ptr<ploutus::signal::signal_server_t> ss, std::shared_ptr<i::sender_i> td)
    : td_(td), ss_(ss)
{
    assert(td_);
    assert(ss_);
}

std::shared_ptr<td_console_t> td_console_t::new_console(std::shared_ptr<ploutus::signal::signal_server_t> ss, std::shared_ptr<i::sender_i> trader)
{
    return std::shared_ptr<td_console_t>(new td_console_t(std::move(ss), std::move(trader)));
}

std::shared_ptr<order_handler_t> td_console_t::order_handler_for(const std::string& contract)
{
    auto oh_it = order_handlers_.find(contract);
    if (oh_it != order_handlers_.end())
    {
        return oh_it->second;
    }

    auto lw_it = losswins_.find(contract);
    if (lw_it != losswins_.end())
    {
        return lw_it->second->get_order_handler();
    }

    return nullptr;
}

void td_console_t::recv(const msg_t& msg)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (msg.type == msg_t::ACK_SIG)
    {
        return;
    }
    else if (msg.type == msg_t::SUB_MKT)
    {
        return;
    }
    else if (msg.type == msg_t::ACK_MKT)
    {
        auto *s = static_cast<ploutus::signal::market_data_t*>(msg.buf);
        auto md_it = market_data_by_contract_.find(s->contract);
        if (md_it == market_data_by_contract_.end())
        {
            auto owned = std::make_shared<ploutus::signal::market_data_t>();
            copy_signal_md(*s, *owned);
            market_data_by_contract_.insert({s->contract, owned});
        }
        else
        {
            copy_signal_md(*s, *md_it->second);
        }
        return;
    }
    else if (msg.type == msg_t::PUB_MKT)
    {
        if (msg.buf != nullptr)
        {
            auto& pb_md = *static_cast<const market_data_t*>(msg.buf);
            auto md_it = market_data_by_contract_.find(pb_md.contract());
            if (md_it != market_data_by_contract_.end())
            {
                update_signal_md_from_pb(*md_it->second, pb_md);
            }
        }

        if (flat_)
        {
            bool tmp = true;
            for (auto it = flat_code_.begin(); it != flat_code_.end(); it++)
            {
                if (!it->second.done)
                {
                    tmp = false;
                    auto s = market_data_by_contract_.find(it->first);
                    if (s == market_data_by_contract_.end())
                    {
                        PLOUTUS_UNREACHABLE("[td_console] market data not found for {}", it->first);
                    }

                    if (s->second->max_price > 0)
                    {
                        if (it->second.position > 0)
                        {
                            PLOUTUS_LOGI("[td_console] <flatOrder> execute losswin_loss order {}", it->first);
                            place_losswin_loss_order(it->first, 0 - it->second.position, 0, s->second->min_price);
                            it->second.done = true;
                        }
                        else
                        {
                            PLOUTUS_LOGI("[td_console] <flatOrder> execute losswin_loss order {}", it->first);
                            place_losswin_loss_order(it->first, 0 - it->second.position, 0, s->second->max_price);
                            it->second.done = true;
                        }
                    }
                    else
                    {
                        PLOUTUS_LOGW("[td_console] <flatOrder> skip {}: max_price <= 0, abort flat for this contract", it->first);
                        it->second.done = true;
                    }
                }
            }

            if (tmp)
            {
                flat_ = false;
            }
        }

        if (change_)
        {
            bool tmp = true;
            for (auto it = change_orders_.begin(); it != change_orders_.end(); it++)
            {
                if (!it->second.done)
                {
                    tmp = false;
                    auto s = market_data_by_contract_.find(it->first);
                    if (s == market_data_by_contract_.end())
                    {
                        PLOUTUS_UNREACHABLE("[td_console] market data not found for {}", it->first);
                    }

                    if (s->second->max_price > 0)
                    {
                        if (it->second.dir == LEFT)
                        {
                            if (it->second.volume > 0)
                            {
                                PLOUTUS_LOGI("[td_console] <changeOrder> execute losswin_loss order {} {}", it->first, it->second.volume);
                                place_losswin_loss_order(it->first, 0 - it->second.volume, 0, s->second->min_price);
                                it->second.done = true;
                            }
                            else
                            {
                                PLOUTUS_LOGI("[td_console] <changeOrder> execute losswin_loss order {} {}", it->first, it->second.volume);
                                place_losswin_loss_order(it->first, 0 - it->second.volume, 0, s->second->max_price);
                                it->second.done = true;
                            }
                        }
                        else
                        {
                            if (it->second.volume > 0)
                            {
                                PLOUTUS_LOGI("[td_console] <changeOrder> execute losswin_loss order {} {}", it->first, it->second.volume);
                                place_losswin_loss_order(it->first, 0 - it->second.volume, 0, s->second->max_price);
                                it->second.done = true;
                            }
                            else
                            {
                                PLOUTUS_LOGI("[td_console] <changeOrder> execute losswin_loss order {} {}", it->first, it->second.volume);
                                place_losswin_loss_order(it->first, 0 - it->second.volume, 0, s->second->min_price);
                                it->second.done = true;
                            }
                        }
                    }
                    else
                    {
                        PLOUTUS_LOGW("[td_console] <changeOrder> skip {}: max_price <= 0, abort change for this contract", it->first);
                        it->second.done = true;
                    }
                }
            }

            if (tmp)
            {
                change_ = false;
            }
        }
        return;
    }
    else if (msg.type == msg_t::PUB_SIG)
    {
        PLOUTUS_LOGI("[td_console] recv PUB_SIG msg");
    }
    else if (msg.type == msg_t::ORD_STS)
    {
        const char* status_str = "UNKNOWN";
        auto& result = *static_cast<order_result_t*>(msg.buf);
        switch (result.status())
        {
            case order_result_t::NEW:
                status_str = "NEW";
                break;
            case order_result_t::ACCEPT:
                status_str = "ACCEPT";
                break;
            case order_result_t::FILLED:
                status_str = "FILLED";
                break;
            case order_result_t::PARTIAL:
                status_str = "PARTIAL";
                break;
            case order_result_t::CANCEL:
                status_str = "CANCEL";
                break;
            case order_result_t::REJECT:
                status_str = "REJECT";
                break;
            default:
                break;
        }
        PLOUTUS_LOGI("[td_console] {} order <{}>(local) <{}>(exchange) status={}(done={}) price={:.3f} volume={} remain={}",
            std::string(calendar_time_t::from_nano_since_epoch(result.timestamp())),
            result.local_id(), result.exchange_id(), status_str, result.done(),
            result.price(), result.volume(), result.remain_volume());
        return;
    }
    else if (msg.type == msg_t::AKU_MKT)
    {
        PLOUTUS_LOGI("[td_console] unsubscribe market data");
    }
    else if (msg.type == msg_t::AKU_SIG)
    {
        PLOUTUS_LOGI("[td_console] unsubscribe signals");
    }
    else if (msg.type == msg_t::POS_STS)
    {
        auto& result = *static_cast<query_position_t*>(msg.buf);
        PLOUTUS_LOGI("[td_console] query position result");
        int size = result.info_size();
        for (int i = 0; i < size; i++)
        {
            const int64_t pos = result.info(i).ydposition() + result.info(i).todayposition();
            PLOUTUS_LOGI("[td_console] contract {} pos {} x_enter {}",
                result.info(i).contract(),
                pos,
                result.info(i).opencost());

            if (flat_ && pos != 0)
            {
                flat_contract(result.info(i).contract(), static_cast<double>(pos));
            }
        }
        return;
    }
    else if (msg.type == msg_t::DEPTH_STS)
    {
        auto& result = *static_cast<query_depth_result*>(msg.buf);
        PLOUTUS_LOGI("[td_console] query depth result");
        int size = result.data_size();
        for (int i = 0; i < size; i++)
        {
            PLOUTUS_LOGI("[td_console] contract={} openPrice={} tradingDay={} volume={} openInterest={} lastPrice={} preClose={} high={} low={} upperLimit={} lowerLimit={}",
                result.data(i).contract(),
                result.data(i).openprice(),
                result.data(i).tradingday(),
                result.data(i).volume(),
                result.data(i).openinterest(),
                result.data(i).lastprice(),
                result.data(i).precloseprice(),
                result.data(i).highestprice(),
                result.data(i).lowestprice(),
                result.data(i).upperlimitprice(),
                result.data(i).lowerlimitprice());
        }
        return;
    }
    else if (msg.type == msg_t::COMIS_STS)
    {
        auto& result = *static_cast<query_commission_result*>(msg.buf);
        PLOUTUS_LOGI("[td_console] commission contract={} succeed={} openRatioByMoney={} openRatioByVolume={} closeRatioByMoney={} closeRatioByVolume={} closeTodayRatioByMoney={} closeTodayRatioByVolume={}",
            result.contract(),
            result.succeed(),
            result.openratiobymoney(),
            result.openratiobyvolume(),
            result.closeratiobymoney(),
            result.closeratiobyvolume(),
            result.closetodayratiobymoney(),
            result.closetodayratiobyvolume());
        return;
    }
    else if (msg.type == msg_t::INSTR_STS)
    {
        auto& result = *static_cast<query_instrument_result*>(msg.buf);
        PLOUTUS_LOGI("[td_console] query instrument result");
        int size = result.data_size();
        for (int i = 0; i < size; i++)
        {
            PLOUTUS_LOGI("[td_console] contract={} openDate={} expireDate={} startDelivDate={} volumeMultiple={} priceTick={} longMarginRatio={} shortMarginRatio={}",
                result.data(i).contract(),
                result.data(i).opendate(),
                result.data(i).expiredate(),
                result.data(i).startdelivdate(),
                result.data(i).volumemultiple(),
                result.data(i).pricetick(),
                result.data(i).longmarginratio(),
                result.data(i).shortmarginratio());
        }
        return;
    }
    else
    {
        PLOUTUS_LOGW("[td_console] unexpected msg type {}", static_cast<int>(msg.type));
        return;
    }
}

void td_console_t::place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int oper)
{
    place_order_t place;
    place.set_timestamp(calendar_time_t::local_time().nano_since_epoch());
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
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    std::vector<std::thread> multithread;
    for (int i = 0; i < thread_num; i++)
    {
        multithread.push_back(std::thread(&td_console_t::place_order, this, contract, price, volume, time_condition, direction, oper));
    }

    std::for_each(multithread.begin(), multithread.end(), [](std::thread& t){ t.join(); });
}

void td_console_t::cancel_order(uint64_t local_id, const std::string& exchange_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    td_->send(msg, shared_from_this());
}

void td_console_t::query_order(const std::string& query_str, const int& kind)
{
    query_order_t query;
    query.set_contract(query_str);
    query.set_kind(query_order_t::type_t(kind));
    msg_t msg = { msg_t::QUE_ORD, &query };
    td_->send(msg, shared_from_this());
}

void td_console_t::send_contract(std::string contract, std::shared_ptr<i::receptor_i> recv)
{
    subscription_t subscription;
    subscription.set_name(contract);
    subscription.set_is_local(true);
    msg_t msg = { msg_t::SUB_SYM, &subscription };
    ss_->send(msg, recv);
}

void td_console_t::flat_contract(std::string contract, double volume)
{
    flat_data_t s;
    s.price = 0;
    s.done = false;
    s.position = static_cast<int>(volume);
    flat_code_[contract] = s;
    add_contract(contract, "Flat", int(LOSSWIN));
}

void td_console_t::change_position(const std::string& str1, int64_t volume1, const std::string& str2, int64_t volume2)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    change_orders_.clear();
    change_order_t left, right;
    left.volume = volume1;
    left.dir = LEFT;
    left.done = false;
    right.volume = volume2;
    right.dir = RIGHT;
    right.done = false;
    change_orders_[str1] = left;
    change_orders_[str2] = right;
    change_ = true;
    add_contract(str1, "SWITCH", int(LOSSWIN));
    add_contract(str2, "SWITCH", int(LOSSWIN));
}

void td_console_t::place_flat_order()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    flat_code_.clear();
    flat_ = true;
    query_order("", 3);
}

void td_console_t::add_contract(std::string contract, std::string tag, int type)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    std::string symb = symbol_parser_t::get_symbol(contract);
    if (symb == std::string(""))
    {
        PLOUTUS_LOGW("[td_console] no such contract");
    }

    if (losswins_.find(contract) != losswins_.end() || order_handlers_.find(contract) != order_handlers_.end())
    {
        return;
    }

    double ticksize = symbol_parser_t::get_ticksize(contract);
    if (type == ORDERHAND)
    {
        auto order_h = std::make_shared<order_handler_t>(contract, tag, ticksize, std::make_shared<position_monitor_t>(contract), td_, nullptr);
        order_handlers_.insert({contract, order_h});
        send_contract(symb, order_h);
        return;
    }

    std::shared_ptr<order_handler_t> order_h;
    std::shared_ptr<losswin_handler_t> losswin_handler;
    order_h = std::make_shared<order_handler_t>(contract, tag, ticksize, std::make_shared<position_monitor_t>(contract), td_, nullptr);
    losswin_handler = std::make_shared<losswin_handler_t>(order_h);
    order_h->set_chain(losswin_handler, false);
    losswin_handler->set_chain(shared_from_this());
    losswins_.insert({contract, losswin_handler});
    send_contract(symb, losswin_handler);
}

void td_console_t::gfd_limit_order(std::string contract, int64_t volume, double price)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto handler = order_handler_for(contract);
    if (!handler)
    {
        PLOUTUS_LOGW("[td_console] no order handler for contract {}", contract);
        return;
    }

    handler->gfd_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, price);
}

void td_console_t::smart_market_order(std::string contract, int64_t volume)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto handler = order_handler_for(contract);
    if (!handler)
    {
        PLOUTUS_LOGW("[td_console] no order handler for contract {}", contract);
        return;
    }

    handler->smart_market_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}

void td_console_t::smart_limit_order(std::string contract, int64_t volume)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto handler = order_handler_for(contract);
    if (!handler)
    {
        PLOUTUS_LOGW("[td_console] no order handler for contract {}", contract);
        return;
    }

    handler->smart_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}

void td_console_t::aggressive_limit_order(std::string contract, int64_t volume)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto handler = order_handler_for(contract);
    if (!handler)
    {
        PLOUTUS_LOGW("[td_console] no order handler for contract {}", contract);
        return;
    }

    handler->aggressive_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}

void td_console_t::place_limit_order(std::string contract, int64_t volume, double price, int32_t time_cond)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto handler = order_handler_for(contract);
    if (!handler)
    {
        PLOUTUS_LOGW("[td_console] no order handler for contract {}", contract);
        return;
    }

    handler->place_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, price, static_cast<place_order_t::time_condition_t>(time_cond));
}

void td_console_t::place_losswin_limit_order(std::string contract, int64_t volume, double target_price, double profit_px, double loss_px)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    PLOUTUS_LOGI("[td_console] profit_px={} loss_px={} target_price={}", profit_px, loss_px, target_price);
    auto it = losswins_.find(contract);
    if (it == losswins_.end())
    {
        PLOUTUS_LOGW("[td_console] no losswin handler for contract {}", contract);
        return;
    }

    it->second->place_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, target_price, profit_px, loss_px);
}

void td_console_t::place_losswin_market_order(std::string contract, int64_t volume, double profit_px, double loss_px)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    PLOUTUS_LOGI("[td_console] profit_px={} loss_px={}", profit_px, loss_px);
    auto it = losswins_.find(contract);
    if (it == losswins_.end())
    {
        PLOUTUS_LOGW("[td_console] no losswin handler for contract {}", contract);
        return;
    }

    it->second->place_market_order(calendar_time_t::local_time().nano_since_epoch(), volume, profit_px, loss_px);
}

void td_console_t::place_losswin_win_order(std::string contract, int64_t volume, double filled_price, double profit_px, double loss_px)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    PLOUTUS_LOGI("[td_console] profit_px={} loss_px={} filled_price={}", profit_px, loss_px, filled_price);
    auto it = losswins_.find(contract);
    if (it == losswins_.end())
    {
        PLOUTUS_LOGW("[td_console] no losswin handler for contract {}", contract);
        return;
    }

    it->second->place_win_order(calendar_time_t::local_time().nano_since_epoch(), volume, filled_price, profit_px, loss_px);
}

void td_console_t::place_losswin_loss_order(std::string contract, int64_t volume, double filled_price, double loss_px)
{
    assert(ss_);
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    PLOUTUS_LOGI("[td_console] volume={} loss_px={} filled_price={}", volume, loss_px, filled_price);
    auto it = losswins_.find(contract);
    if (it == losswins_.end())
    {
        PLOUTUS_LOGW("[td_console] no losswin handler for contract {}", contract);
        return;
    }

    it->second->place_loss_order(calendar_time_t::local_time().nano_since_epoch(), volume, filled_price, loss_px);
}
