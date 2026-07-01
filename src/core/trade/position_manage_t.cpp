
/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_manage_t 实现 — get_direction 区分开平，check_max_size/check_margin 拒单，on_result 更新在途量。
 */

#include "conf/conf_t.h"
#include "position_manage_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/risk_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <cmath>

using namespace ploutus::trade;
using ploutus::utils::risk_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::conf::conf_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_customercapital_t;
using ploutus::protobuf::place_order_t_direction_t;

static const char* const _LOG = "[PositionManager]: ";
thread_local bool g_processing_volume_committed = false;

position_manage_t::position_manage_t(const std::shared_ptr<order_handler_i>& handler, bool allow_close_today)
    : order_handler_i(handler), allow_close_today_(allow_close_today)
{
    reload_config();
    reload_position();
}

std::shared_ptr<position_manage_t> position_manage_t::new_position_manager(bool allow_close_today, const std::shared_ptr<order_handler_i>& handler)
{
    return std::shared_ptr<position_manage_t>(new position_manage_t(handler, allow_close_today));
}

position_manage_t::~position_manage_t()
{
}

void position_manage_t::reset_margin(long diff)
{
    std::unique_lock<std::mutex> lock(mutex_);
    config_.remain_margin += diff;
    PLOUTUS_LOGI("{} diff margin {}, reset margin {}", _LOG, diff, config_.remain_margin);
}

void position_manage_t::reload_config()
{
    config_.remain_margin = risk_parser_t::get_double_param("total_margin");
    capital_from_conf_ = config_.remain_margin > 0;
    if (capital_from_conf_)
    {
        PLOUTUS_LOGI("{} capital from conf; CUSCAP_STS will not apply to remain_margin (conf 为准)", _LOG);
    }

    config_.default_max_size = risk_parser_t::get_int_param("default_max_size");
    config_.default_max_net_size = risk_parser_t::get_int_param("default_max_net_size");
    PLOUTUS_LOGI("{} Initializing: allow_close_today {} remain_margin {} default_max_net_size {} default_max_size {}", 
        _LOG, allow_close_today_, config_.remain_margin, config_.default_max_net_size, config_.default_max_size);

    for (auto it : risk_parser_t::get_map_param("margin"))
    {
        config_.contract2margin[symbol_parser_t::get_contract(it.first)] = it.second;
        PLOUTUS_LOGI("{} Initializing: symbol {} contract {} margin {}", _LOG, it.first, symbol_parser_t::get_contract(it.first), it.second);
    }

    for (auto it : risk_parser_t::get_map_param("max_size"))
    {
        config_.contract2max_size[symbol_parser_t::get_contract(it.first)] = it.second;
        PLOUTUS_LOGI("{} Initializing: symbol {} contract {} max_size {}", _LOG, it.first, symbol_parser_t::get_contract(it.first), it.second);
    }

    for (auto it : risk_parser_t::get_map_param("max_net_size"))
    {
        config_.contract2max_net_size[symbol_parser_t::get_contract(it.first)] = it.second;
        PLOUTUS_LOGI("{} Initializing: symbol {} contract {} max_net_size {}", _LOG, it.first, symbol_parser_t::get_contract(it.first), it.second);
    }

    for (auto it : risk_parser_t::get_map_param("close_order"))
    {
        config_.contract2closeOrder[symbol_parser_t::get_contract(it.first)] = it.second;
        PLOUTUS_LOGI("{} Initializing: symbol {} contract {} close_order_type {}", _LOG, it.first, symbol_parser_t::get_contract(it.first), it.second);
    }

    config_.contract2max_price.clear();
    config_.contract2min_price.clear();
    const conf_t::json_t symbol_root(conf_t::get("symbol"));
    for (const auto& member : symbol_root.getMemberNames())
    {
        const auto& sym = symbol_root[member];
        if (!sym.isMember("contract") || !sym.isMember("max_price") || !sym.isMember("min_price"))
        {
            continue;
        }

        const auto contract = sym["contract"].asString();
        const double max_price = sym["max_price"].asDouble();
        const double min_price = sym["min_price"].asDouble();
        if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
        {
            config_.contract2max_price[contract] = max_price;
            config_.contract2min_price[contract] = min_price;
            PLOUTUS_LOGI("{} Initializing: symbol {} contract {} max_price {} min_price {}", _LOG, member, contract, max_price, min_price);
        }
    }
}

namespace
{
    bool has_conf_position_maps()
    {
        return !risk_parser_t::get_map_param("long_yesterday").empty()
            || !risk_parser_t::get_map_param("short_yesterday").empty()
            || !risk_parser_t::get_map_param("long_today").empty()
            || !risk_parser_t::get_map_param("short_today").empty();
    }
} // namespace

void position_manage_t::reload_position()
{
    for (auto it : risk_parser_t::get_map_param("short_today"))
    {
        PLOUTUS_LOGI("{} found today contract {} pos {}", _LOG, it.first, it.second);
        assert(it.second <= 0);
        positions_[it.first].shorten = it.second;
    }

    for (auto it : risk_parser_t::get_map_param("long_today"))
    {
        PLOUTUS_LOGI("{} found today contract {} pos {}", _LOG, it.first, it.second);
        assert(it.second >= 0);
        positions_[it.first].bought = it.second;
    }

    for (auto it : risk_parser_t::get_map_param("long_yesterday"))
    {
        PLOUTUS_LOGI("{} found yeseterday contract {} pos {}", _LOG, it.first, it.second);
        assert(it.second >= 0);
        positions_[it.first].bought_yesterday = it.second;
    }

    for (auto it : risk_parser_t::get_map_param("short_yesterday"))
    {
        PLOUTUS_LOGI("{} found yesterday contract {} pos {}", _LOG, it.first, it.second);
        assert(it.second <= 0);
        positions_[it.first].shorten_yesterday = it.second;
    }

    PLOUTUS_LOGI("{} Existing positions", _LOG);

    for (auto it : positions_)
    {
        PLOUTUS_LOGI("{} contract {} bought_yesterday {} bought {} shorten_yesterday {} shorten {} buying {} shorting {} selling {} covering {} ",
            _LOG, it.first, it.second.bought_yesterday, it.second.bought, it.second.shorten_yesterday, it.second.shorten, it.second.buying, it.second.shorting, it.second.selling, it.second.covering);
    }

    positions_from_conf_ = has_conf_position_maps();
    if (positions_from_conf_)
    {
        PLOUTUS_LOGI("{} positions from conf; POS_STS will not add to ledger (conf 为准)", _LOG);
    }
}

void position_manage_t::update_price_limits(const std::string& contract, double max_price, double min_price)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
    {
        config_.contract2max_price[contract] = max_price;
        config_.contract2min_price[contract] = min_price;
        PLOUTUS_LOGI("{} update_price_limits contract {} max_price {} min_price {}", _LOG, contract, max_price, min_price);
    }
    else
    {
        config_.contract2max_price.erase(contract);
        config_.contract2min_price.erase(contract);
        PLOUTUS_LOGW("{} update_price_limits contract {} cleared invalid max {} min {}", _LOG, contract, max_price, min_price);
    }
}

bool position_manage_t::check_price_limit(const std::string& contract, double price) const
{
    if (price <= 0.0)
    {
        return true;
    }

    const auto max_it = config_.contract2max_price.find(contract);
    const auto min_it = config_.contract2min_price.find(contract);
    if (max_it == config_.contract2max_price.end() || min_it == config_.contract2min_price.end())
    {
        return true;
    }

    const double max_price = max_it->second;
    const double min_price = min_it->second;
    if (!(max_price > 0.0 && min_price > 0.0 && max_price >= min_price))
    {
        return true;
    }

    if (!std::isfinite(price))
    {
        return false;
    }

    return price >= min_price && price <= max_price;
}

bool position_manage_t::pre_place_order(place_order_t& order, order_result_t& result)
{
    g_processing_volume_committed = false;
    auto price = order.price();
    auto volume = order.volume();
    auto& contract = order.contract();
    
    std::unique_lock<std::mutex> lock(mutex_);
    if (!check_price_limit(contract, price))
    {
        result.set_status(order_result_t::REJECT);
        result.set_reason(order_result_t::EXCEED_PRICE_LIMIT);
        result.set_done(true);
        PLOUTUS_LOGI("{} [pre_place_order] REJECT price {} outside [{}, {}] contract {}", 
            _LOG, price, config_.contract2min_price.at(contract), config_.contract2max_price.at(contract), contract);
        return false;
    }

    if (!check_max_size(contract, volume))
    {
        result.set_status(order_result_t::REJECT);
        result.set_reason(order_result_t::EXCEED_MAX_POS);
        result.set_done(true);
        return false;
    }

    place_order_t_direction_t direction;
    get_direction(contract, volume, price, order.direction(), direction);

    if (direction == place_order_t::OPEN && !check_margin(contract, volume, price))
    {
        result.set_status(order_result_t::REJECT);
        result.set_reason(order_result_t::EXCEED_MARGIN);
        result.set_done(true);
        PLOUTUS_LOGI("{} [pre_place_order] contract {} volume {} exceed max margin", _LOG, order.contract(), order.volume());
        return false;
    }

    order.set_direction(direction);
    add_processing_volume(contract, direction, volume);
    g_processing_volume_committed = true;
    PLOUTUS_LOGD("{} [pre_place_order] direct {} contract {} volume {}", _LOG, direction, contract, volume);
    return true;
}

bool position_manage_t::post_place_order(place_order_t& order, order_result_t&, const bool success)
{
    if (!success && g_processing_volume_committed)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        add_processing_volume(order.contract(), order.direction(), order.volume(), true);
        g_processing_volume_committed = false;
    }
    return success;
}

void position_manage_t::pre_on_result(protobuf::order_result_t& result)
{
    if (result.status() == protobuf::order_result_t::NEW)
    {
        PLOUTUS_LOGE("{} [pre_on_result] recv NEW exchange_id {} contract {}", _LOG, result.exchange_id(), result.contract());
        return;
    }

    if (result.status() == protobuf::order_result_t::ACCEPT)
    {
        PLOUTUS_LOGD("{} [pre_on_result] recv ACCEPT exchange_id {} contract {}", _LOG, result.exchange_id(), result.contract());
        return;
    }
    
    int volume = result.volume();
    int cancel = result.cancel();
    double old_price = result.avg_filled_px();
    int total_volume = result.remain_volume() + result.filled_volume() + result.cancel_volume();
    auto& position = positions_[result.contract()];

    if (volume != 0)
    {
        result.set_avg_filled_px(((result.filled_volume()-volume)*old_price + volume*result.price()) / result.filled_volume());
    }
    
    PLOUTUS_LOGD("{} [pre_on_result] contract {} volume {} cancel {} avg_px {}->{} remain_volume {} filled_volume {} cancel_volume {} direction {} ",
        _LOG, result.contract(), result.volume(), result.cancel(), old_price, result.avg_filled_px(), result.remain_volume(), result.filled_volume(), result.cancel_volume(), result.direction());

    auto margin_rate = config_.contract2margin[result.contract()];
    auto multi = symbol_parser_t::get_multiplier(result.contract());

    if (result.direction() == place_order_t::OPEN)
    {
        if (total_volume > 0)
        {
            position.bought += volume;
            position.buying -= volume+cancel;
            //config_.remain_margin -= margin_rate * abs(volume) * multi * result.price();
        }
        else
        {
            position.shorten += volume;
            position.shorting -= volume+cancel;
            //config_.remain_margin -= margin_rate * abs(volume) * multi * result.price();
        }
    }
    else if (result.direction() == place_order_t::CLOSE_TODAY)
    {
        if (total_volume > 0)
        {
            position.shorten += volume;
            position.covering -= volume+cancel;
            //config_.remain_margin += margin_rate * abs(volume) * multi * result.price();
        } 
        else
        {
            position.bought += volume;
            position.selling -= volume+cancel;
            //config_.remain_margin += margin_rate * abs(volume) * multi * result.price();
        }
    }
    else if (result.direction() == place_order_t::CLOSE_YESTERDAY)
    {
        if (total_volume > 0)
        {
            position.shorten_yesterday += volume;
            position.covering_yesterday -= volume+cancel;
            //config_.remain_margin += margin_rate * abs(volume) * multi * result.price();
        }
        else
        {
            position.bought_yesterday += volume;
            position.selling_yesterday -= volume+cancel;
            //config_.remain_margin += margin_rate * abs(volume) * multi * result.price();
        }
    }
    // we ignore intermedian states of ioc orders
    // there set volume/cancel/price as
    // filled_volume/cancel_volume/avg_filled_px if IOC order is done
    int64_t buy = position.bought_yesterday + position.bought + position.buying;
    int64_t shortt = abs(position.shorten_yesterday + position.shorten + position.shorting);

    // update margin cost
    int64_t cost_pos = buy > shortt ? buy - position.max_pos : shortt - position.max_pos;
    position.margin_cost = margin_rate * cost_pos * position.margin_price * multi;

    PLOUTUS_LOGI("{} [pre_on_result] remain margin {}, contract {}, margin cost {}", _LOG, config_.remain_margin, result.contract(), position.margin_cost);

    if (result.done() && result.time_condition() == 0)
    {
        result.set_volume(result.filled_volume());
        result.set_cancel(result.cancel_volume());
        result.set_price(result.avg_filled_px());
    }

    print_positions(result.contract());
}

void position_manage_t::post_on_result(protobuf::order_result_t&)
{
}

bool position_manage_t::check_margin(const std::string& contract, const int64_t volume, const double price)
{
    auto multi = symbol_parser_t::get_multiplier(contract);
    auto margin_rate = config_.contract2margin[contract];
    auto & pos = positions_[contract];
    int64_t buy = pos.bought_yesterday + pos.bought + pos.buying;
    int64_t shortt = pos.shorten_yesterday + pos.shorten + pos.shorting;
    pos.margin_price = price;

    if (volume < 0 && buy >= abs(shortt + volume))
    {
        PLOUTUS_LOGI("{} [check_margin] opening short, long >= short+volume", _LOG);
        return true;
    }

    if (volume > 0 && (buy + volume) <= abs(shortt))
    {
        PLOUTUS_LOGI("{} [check_margin] opening long, long + volume <= short", _LOG);
        return true;
    }

    auto cost_pos = volume > 0 ? (buy + volume) - pos.max_pos : abs(shortt + volume) - pos.max_pos;
    pos.margin_cost = margin_rate * cost_pos * price * multi;
    int64_t total_cost = 0;
    for (const auto& val : positions_)
    {
        total_cost += val.second.margin_cost;
        PLOUTUS_LOGI("{} [check_margin] {} margin cost {}", _LOG, val.first, val.second.margin_cost);
    }

    PLOUTUS_LOGI("{} [check_margin] contract {}, volume {}, buy {}, shortt {}, max_pos {}, margin {}, cost_pos {}, price {}, cost_margin {}", _LOG, contract, volume, buy, shortt, pos.max_pos, config_.remain_margin, cost_pos, price, total_cost);
    return config_.remain_margin > total_cost;
}

bool position_manage_t::check_max_size(const std::string& contract, const int64_t volume)
{
    if (config_.contract2max_size.find(contract) == config_.contract2max_size.end())
    {
        PLOUTUS_LOGI("{} CANNOT find max_size for contract {} use default value {}", _LOG, contract, config_.default_max_size);
        config_.contract2max_size[contract] = config_.default_max_size;
    }

    if (config_.contract2max_net_size.find(contract) == config_.contract2max_net_size.end())
    {
        PLOUTUS_LOGI("{} CANNOT find max_net_size for contract {} use default value {}", _LOG, contract, config_.default_max_net_size);
        config_.contract2max_net_size[contract] = config_.default_max_net_size;
    }
    
    int max_size = config_.contract2max_size[contract];
    int max_net_size = config_.contract2max_net_size[contract];
    
    auto& position = positions_[contract];
    auto cur_volume = position.bought_yesterday + position.shorten_yesterday + position.bought + position.shorten + position.buying + position.shorting + position.selling + position.covering;

    if (abs(cur_volume + volume) > max_net_size)
    {
        PLOUTUS_LOGI("{} [check_max_size] REJECT order due to max_net_size contract {} volume {} current volume {} max_net_size {} ", _LOG, contract, volume, cur_volume, max_net_size);
        return false;
    }

    bool exceed_max_size = (volume > 0) ? (position.bought+volume > max_size) : (position.shorten+volume<-max_size);
    if (exceed_max_size)
    {
        PLOUTUS_LOGI("{} [check_max_size] REJECT order due to max_size contract {} bought {} shorten {} volume {} max_size {} ", _LOG, contract, position.bought, position.shorten, volume, max_size);
        return false;
        
    }
    return true;
}

void position_manage_t::print_positions(const std::string& contract)
{
    if (config_.contract2max_size.find(contract) == config_.contract2max_size.end())
    {
        PLOUTUS_LOGE("{} CANNOT find max_size for contract {}. use default value {}", _LOG, contract, config_.default_max_size);
        config_.contract2max_size[contract] = config_.default_max_size;
    }

    if (config_.contract2max_net_size.find(contract) == config_.contract2max_net_size.end())
    {
        PLOUTUS_LOGE("{} CANNOT find max_net_size for contract {}. use default value {}", _LOG, contract, config_.default_max_net_size);
        config_.contract2max_net_size[contract] = config_.default_max_net_size;
    }
    auto& position = positions_[contract];

    PLOUTUS_LOGD("{} contract: {} max_size: {} max_net_size: {} bought_yest {} bought {} shorten_yest {} "
        "shorten {} buying {} shorting {} selling_yest {} selling {} covering_yest {} covering {}",
        _LOG, contract, config_.contract2max_size[contract], config_.contract2max_net_size[contract],
        position.bought_yesterday, position.bought, position.shorten_yesterday, position.shorten, position.buying,
        position.shorting, position.selling_yesterday, position.selling, position.covering_yesterday, position.covering);
}

void position_manage_t::get_direction(const std::string& contract, const int64_t volume, const double price, const place_order_t_direction_t& origin_direction, place_order_t_direction_t& direction)
{
    print_positions(contract);
    // contract2closeOrder: 0, 1, 2, 3, close mode is only meaningful to shfe
    // 0: close today position by opening oppsite, ydpos prior when margin insufficient
    // 1: close today position by opening oppsite, tdpos prior when margin insufficient
    // 2: close today position by flatten, ydpos prior
    // 3: close today position by flatten, tdpos prior
    // 10: origin direction
    auto& position = positions_[contract];
    if (config_.contract2closeOrder.find(contract) == config_.contract2closeOrder.end())
     {
        PLOUTUS_LOGE("{} CANNOT find closeOrder for contract {}. use default value {}", _LOG, contract, 0);
        config_.contract2closeOrder[contract] = 0.0;
    }

    if (config_.contract2closeOrder[contract] == 10)
    {
        direction = origin_direction;
        PLOUTUS_LOGI("{} keep origin direction {}, contract {}", _LOG, direction, contract);
        return;
    }

    direction = place_order_t::OPEN; //default
    if (volume == 0) 
    {
        return;
    }

    bool has_tdpos, has_ydpos;
    if (volume > 0)
    {
        has_tdpos = allow_close_today_ && position.shorten + position.covering + volume <= 0;
        has_ydpos = position.shorten_yesterday + position.covering_yesterday + volume <= 0;
    }

    if (volume < 0)
    {
        has_tdpos = allow_close_today_ && position.bought + position.selling + volume >= 0;
        has_ydpos = position.bought_yesterday + position.selling_yesterday + volume >= 0;
    }

    if (!check_margin(contract, volume, price))
    {
        if (config_.contract2closeOrder[contract] == 0 || config_.contract2closeOrder[contract] == 2)
        {
            if (has_ydpos)
            {
                direction = place_order_t::CLOSE_YESTERDAY;
                PLOUTUS_LOGI("{} margin insufficient, mode {}, close yd {}", _LOG, config_.contract2closeOrder[contract], contract);
            }
            else if (has_tdpos)
            {
                direction = place_order_t::CLOSE_TODAY;
                PLOUTUS_LOGI("{} margin insufficient, mode {}, close td {}", _LOG, config_.contract2closeOrder[contract], contract);
            }
            else
            {
                PLOUTUS_LOGI("{} margin insufficient but no position to close by mode {}", _LOG, config_.contract2closeOrder[contract]);
            }
        }
        else if (config_.contract2closeOrder[contract] == 1 || config_.contract2closeOrder[contract] == 3)
        {
            if (has_tdpos)
            {
                direction = place_order_t::CLOSE_TODAY;
                PLOUTUS_LOGI("{} margin insufficient, mode {}, close td {}", _LOG, config_.contract2closeOrder[contract], contract);
            }
            else if (has_ydpos)
            {
                direction = place_order_t::CLOSE_YESTERDAY;
                PLOUTUS_LOGI("{} margin insufficient, mode {}, close yd {}", _LOG, config_.contract2closeOrder[contract], contract);
            }
            else
            {
                PLOUTUS_LOGI("{} margin insufficient but no position to close by mode {}", config_.contract2closeOrder[contract], _LOG);
            }
        }
    }
    else
    {
        if (config_.contract2closeOrder[contract] == 2 && has_ydpos && !position.already_open)
        {
            direction = place_order_t::CLOSE_YESTERDAY;
            PLOUTUS_LOGI("{} margin sufficient, mode 2, close yd {}", _LOG, contract);
        }
        else if(config_.contract2closeOrder[contract] == 3 && has_tdpos)
        {
            direction = place_order_t::CLOSE_TODAY;
            PLOUTUS_LOGI("{} margin sufficient, mode 3, close td {}", _LOG, contract);
        }
    }

    PLOUTUS_LOGI("{} mode {}, {}, direction {}", _LOG, config_.contract2closeOrder[contract], contract, direction);
    if (direction == place_order_t::OPEN)
    {
        position.already_open = true;
    }
    /*
    if (volume > 0)
    {
        if (allow_close_today_
                 && position.shorten + position.covering + volume <= 0)
        {
            // close today
            if (config_.contract2closeOrder[contract] <= 0) {
                direction = place_order_t::CLOSE_TODAY;
            }
            // open opposite today
            else {
                // because of the very high commission rate for closing today
                // (e.g 100 times of close yesterday), we would rather open in
                // the opposite direction, instead of closing today, if margin allowed
                if (check_margin(contract, volume, price)) {
                    direction = place_order_t::OPEN;
                }
                else {
                    direction = place_order_t::CLOSE_TODAY;
                }
            }
        }
        else if (position.shorten_yesterday + position.covering_yesterday + volume <= 0)
        {
            direction = place_order_t::CLOSE_YESTERDAY;
        }
        else
        {
            direction = place_order_t::OPEN;
        }
    }
    else if (volume < 0)
    {
        if (allow_close_today_
                 && position.bought + position.selling + volume >= 0)
        {
            if (config_.contract2closeOrder[contract] <= 0) {
                direction = place_order_t::CLOSE_TODAY;
            }
            else {
                if (check_margin(contract, volume, price)) {
                    direction = place_order_t::OPEN;
                }
                else {
                    direction = place_order_t::CLOSE_TODAY;
                }
            }
        }
        else if (position.bought_yesterday + position.selling_yesterday + volume >= 0)
        {
            direction = place_order_t::CLOSE_YESTERDAY;
        }
        else
        {
            direction = place_order_t::OPEN;
        }
    }
    */
}

void position_manage_t::add_processing_volume(const std::string& contract, place_order_t_direction_t direction, const int64_t volume, const bool is_undo)
{
    auto& position = positions_[contract];
    if (direction == place_order_t::OPEN)
    {
        if (volume > 0)
            position.buying += is_undo ? -volume : volume;
        else
            position.shorting += is_undo ? -volume : volume;
    }
    else if(direction == place_order_t::CLOSE_TODAY)
    {
        if (volume > 0)
            position.covering += is_undo ? -volume : volume;
        else
            position.selling += is_undo ? -volume : volume;
    }
    else if (direction == place_order_t::CLOSE_YESTERDAY)
    {
        if (volume > 0)
            position.covering_yesterday += is_undo ? -volume : volume;
        else
            position.selling_yesterday += is_undo ? -volume : volume;
    }
}

void position_manage_t::on_position(const protobuf::query_position_t& pos)
{
    if (positions_from_conf_)
    {
        PLOUTUS_LOGI("{} [onpos] skip POS_STS apply: positions from conf (conf 为准)", _LOG);
        return;
    }

    for (int i = 0; i < pos.info_size(); ++i)
    {
        auto info = pos.info(i);
        std::string contract = info.contract();
        position_t& position = positions_[contract];
        if (info.ydposition() > 0)
        {
            position.bought_yesterday += info.ydposition();
            PLOUTUS_LOGI("{} [onpos] {} bought_yesterday : {}", _LOG, contract, position.bought_yesterday);
        }
        else if(info.ydposition() < 0)
        {
            position.shorten_yesterday += info.ydposition();
            PLOUTUS_LOGI("{} [onpos] {} shorten_yesterday : {}", _LOG, contract, position.shorten_yesterday);
        }

        if (info.todayposition() > 0)
        {
            position.bought += info.todayposition();
            PLOUTUS_LOGI("{} [onpos] {} bought : {}", _LOG, contract, position.bought);
        }
        else if(info.todayposition() < 0)
        {
            position.shorten += info.todayposition();
            PLOUTUS_LOGI("{} [onpos] {} shorten : {}", _LOG, contract, position.shorten);
        }
        position.max_pos = std::max<int>(int(position.bought_yesterday + position.bought + position.buying),
            std::abs(position.shorten_yesterday + position.shorten + position.shorting));
    }
}

void position_manage_t::on_capital(const protobuf::query_customercapital_t& cap)
{
    if (capital_from_conf_)
    {
        PLOUTUS_LOGI("{} [oncap] skip CUSCAP_STS apply: capital from conf (conf 为准)", _LOG);
        return;
    }

    if (cap.info_size() == 0)
    {
        PLOUTUS_LOGE("{} [oncap] query capital return 0", _LOG);
        return;
    }

    config_.remain_margin = cap.info(0).availablecapital();
    PLOUTUS_LOGI("{} [oncap] remain_margin {}", _LOG, config_.remain_margin);
}
