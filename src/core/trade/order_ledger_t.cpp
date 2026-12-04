/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t.cpp — 唯一账本实现
 */

#include "order_ledger_t.h"

namespace ploutus
{
    namespace trade
    {
    order_ledger_t::order_ledger_t(const bool allow_close_today)
      : allow_close_today_(allow_close_today)
    {
        reload_config();
        reload_position();
    }


    void order_ledger_t::reload_config()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        config_.margin_budget = risk_parser_t::get_double_param("total_margin");
        capital_from_conf_ = config_.margin_budget > 0;
        config_.default_max_size = risk_parser_t::get_int_param("default_max_size");
        config_.default_max_net_size = risk_parser_t::get_int_param("default_max_net_size");

        for (const auto& [symbol, value] : risk_parser_t::get_map_param("margin"))
        {
            config_.contract2margin[symbol_parser_t::get_contract(symbol)] = value;
        }

        for (const auto& [symbol, value] : risk_parser_t::get_map_param("max_size"))
        {
            config_.contract2max_size[symbol_parser_t::get_contract(symbol)] = static_cast<int>(value);
        }

        for (const auto& [symbol, value] : risk_parser_t::get_map_param("max_net_size"))
        {
            config_.contract2max_net_size[symbol_parser_t::get_contract(symbol)] = static_cast<int>(value);
        }

        for (const auto& [symbol, value] : risk_parser_t::get_map_param("close_order"))
        {
            config_.contract2close_order[symbol_parser_t::get_contract(symbol)] = static_cast<int>(value);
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
            }
        }

        for (auto& [contract, position] : positions_)
        {
            position.margin_cost = calc_margin_cost(contract, position);
        }
    }


    void order_ledger_t::reload_position()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        for (const auto& [contract, value] : risk_parser_t::get_map_param("short_today"))
        {
            positions_[contract].shorten = static_cast<int64_t>(value);
        }

        for (const auto& [contract, value] : risk_parser_t::get_map_param("long_today"))
        {
            positions_[contract].bought = static_cast<int64_t>(value);
        }

        for (const auto& [contract, value] : risk_parser_t::get_map_param("long_yesterday"))
        {
            positions_[contract].bought_yesterday = static_cast<int64_t>(value);
        }

        for (const auto& [contract, value] : risk_parser_t::get_map_param("short_yesterday"))
        {
            positions_[contract].shorten_yesterday = static_cast<int64_t>(value);
        }

        positions_from_conf_ = !risk_parser_t::get_map_param("long_yesterday").empty()
            || !risk_parser_t::get_map_param("short_yesterday").empty()
            || !risk_parser_t::get_map_param("long_today").empty()
            || !risk_parser_t::get_map_param("short_today").empty();

        for (auto& [contract, position] : positions_)
        {
            position.margin_cost = calc_margin_cost(contract, position);
        }
    }


    void order_ledger_t::reset_margin(const long diff)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        config_.margin_budget += diff;
    }


    void order_ledger_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
        {
            config_.contract2max_price[contract] = max_price;
            config_.contract2min_price[contract] = min_price;
        }
        else
        {
            config_.contract2max_price.erase(contract);
            config_.contract2min_price.erase(contract);
        }
    }


    ledger_view_t order_ledger_t::view(const std::string& contract) const
    {
        ledger_view_t result;
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = positions_.find(contract);
        if (it != positions_.end())
        {
            result.pos = snapshot(it->second);
        }
        result.margin_budget = config_.margin_budget;
        result.total_margin_cost = total_margin_cost();

        const auto margin = config_.contract2margin.find(contract);
        result.margin_rate = margin == config_.contract2margin.end() ? 0.0 : margin->second;
        result.multiplier = symbol_parser_t::get_multiplier(contract);

        const auto max_size = config_.contract2max_size.find(contract);
        result.max_size = max_size == config_.contract2max_size.end()
            ? config_.default_max_size : max_size->second;
        const auto max_net = config_.contract2max_net_size.find(contract);
        result.max_net_size = max_net == config_.contract2max_net_size.end()
            ? config_.default_max_net_size : max_net->second;

        const auto close_order = config_.contract2close_order.find(contract);
        result.close_order = close_order == config_.contract2close_order.end() ? 0 : close_order->second;
        result.allow_close_today = allow_close_today_;

        const auto max_px = config_.contract2max_price.find(contract);
        const auto min_px = config_.contract2min_price.find(contract);
        if (max_px != config_.contract2max_price.end() && min_px != config_.contract2min_price.end())
        {
            result.max_price = max_px->second;
            result.min_price = min_px->second;
        }
        result.self_trade = build_self_trade_view(contract);
        return result;
    }


    uint64_t order_ledger_t::owner_id(const std::shared_ptr<receptor_i>& receptor)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const receptor_i* key = receptor.get();
        const auto it = owners_.find(key);
        if (it != owners_.end())
        {
            const auto existing = it->second.receptor.lock();
            if (existing == receptor)
            {
                return it->second.id;
            }
        }
        const uint64_t id = next_owner_id_++;
        owners_[key] = owner_t{ id, receptor };
        return id;
    }


    strategy_position_state_t order_ledger_t::strategy_position(const uint64_t owner, const std::string& contract) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto owner_it = strategy_positions_.find(owner);
        if (owner_it == strategy_positions_.end())
        {
            return strategy_position_state_t{};
        }
        const auto contract_it = owner_it->second.find(contract);
        return contract_it == owner_it->second.end() ? strategy_position_state_t{} : contract_it->second;
    }


    int64_t order_ledger_t::strategy_inflight_volume(const uint64_t owner, const std::string& contract) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        int64_t volume = 0;
        for (const auto& entry : inflight_)
        {
            const inflight_order_t& record = entry.second;
            if (!record.result.done() && record.owner_id == owner && record.contract == contract)
            {
                volume += record.result.remain_volume();
            }
        }
        return volume;
    }


    void order_ledger_t::place(const uint64_t id, const decision_t& decision,
        const place_order_t& order, const order_result_t& initial_result,
        const uint64_t owner)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto& record = inflight_[id];
        record.strategy_id = id;
        record.owner_id = owner;
        record.contract = order.contract();
        record.direction = decision.direction();
        record.original_volume = order.volume();
        record.place_order = order;
        record.result = initial_result;

        auto& position = positions_[order.contract()];
        add_processing(position, decision.direction(), order.volume(), false);
        if (decision.direction() == place_order_t::OPEN)
        {
            position.already_open = true;
        }
        position.margin_price = order.price();
        position.margin_cost = calc_margin_cost(order.contract(), position);
    }


    bool order_ledger_t::apply(const uint64_t strategy_id, const order_result_t& incoming)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = inflight_.find(strategy_id);
        if (it == inflight_.end())
        {
            return false;
        }
        auto& record = it->second;
        order_result_t result = incoming;
        if (!result.has_avg_filled_px() && record.last_known_avg_px > 0.0)
        {
            result.set_avg_filled_px(record.last_known_avg_px);
        }

        const int64_t volume = result.filled_volume() - record.result.filled_volume();
        const int64_t cancel = result.cancel_volume() - record.result.cancel_volume();
        if (volume * record.original_volume < 0 || cancel * record.original_volume < 0)
        {
            return false;
        }

        auto& position = positions_[record.contract];
        const int64_t total = result.remain_volume() + result.filled_volume() + result.cancel_volume();

        if (total != 0)
        {
            if (record.direction == place_order_t::OPEN)
            {
                if (total > 0)
                {
                    position.bought += volume;
                    position.buying -= volume + cancel;
                }
                else
                {
                    position.shorten += volume;
                    position.shorting -= volume + cancel;
                }
            }
            else if (record.direction == place_order_t::CLOSE_TODAY)
            {
                if (total > 0)
                {
                    position.shorten += volume;      // 修正：与 CLOSE_YESTERDAY 对齐
                    position.covering -= volume + cancel;
                }
                else
                {
                    position.bought += volume;       // 修正：与 CLOSE_YESTERDAY 对齐
                    position.selling -= volume + cancel;
                }
            }
            else if (record.direction == place_order_t::CLOSE_YESTERDAY)
            {
                if (total > 0)
                {
                    position.shorten_yesterday += volume;
                    position.covering_yesterday -= volume + cancel;
                }
                else
                {
                    position.bought_yesterday += volume;
                    position.selling_yesterday -= volume + cancel;
                }
            }
        }

        // 成交只把在途占用转移为实际持仓占用，不得释放保证金。
        position.margin_cost = calc_margin_cost(record.contract, position);

        if (volume != 0 && record.owner_id != 0)
        {
            auto& strategy = strategy_positions_[record.owner_id][record.contract];
            const double fill_price = result.price() > 0.0 ? result.price() : result.avg_filled_px();

            if (strategy.volume == 0)
            {
                strategy.volume = volume;
                strategy.avg_filled_price = fill_price;
            }
            else if ((volume > 0 && strategy.volume > 0) || (volume < 0 && strategy.volume < 0))
            {
                strategy.avg_filled_price = (strategy.avg_filled_price * strategy.volume
                    + fill_price * volume) / (strategy.volume + volume);
                strategy.volume += volume;
            }
            else
            {
                strategy.volume += volume;
                if (strategy.volume == 0)
                {
                    strategy.avg_filled_price = NAN;
                }
                else if ((strategy.volume > 0 && volume > 0) || (strategy.volume < 0 && volume < 0))
                {
                    strategy.avg_filled_price = fill_price;
                }
            }
        }

        if (result.filled_volume() != 0)
        {
            record.last_known_avg_px = result.avg_filled_px();
        }
        record.result = result;
        return true;
    }


    void order_ledger_t::on_position(const query_position_t& position)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (positions_from_conf_)
        {
            return;
        }

        for (int i = 0; i < position.info_size(); ++i)
        {
            const auto& info = position.info(i);
            auto& current = positions_[info.contract()];
            if (info.ydposition() > 0)
            {
                current.bought_yesterday += info.ydposition();
            }
            else if (info.ydposition() < 0)
            {
                current.shorten_yesterday += info.ydposition();
            }

            if (info.todayposition() > 0)
            {
                current.bought += info.todayposition();
            }
            else if (info.todayposition() < 0)
            {
                current.shorten += info.todayposition();
            }

            if (info.has_settlementprice() && info.settlementprice() > 0.0)
            {
                current.margin_price = info.settlementprice();
            }
            current.margin_cost = calc_margin_cost(info.contract(), current);
        }
    }


    void order_ledger_t::on_capital(const query_customercapital_t& capital)
    {
        if (capital.info_size() == 0)
        {
            return;
        }

        std::unique_lock<std::mutex> lock(mutex_);
        if (capital_from_conf_)
        {
            return;
        }
        // Available 已扣除柜台占用；加回本地估算占用后，统一为总保证金预算。
        config_.margin_budget = capital.info(0).availablecapital() + total_margin_cost();
    }


    void order_ledger_t::map_id(const uint64_t td_id, const uint64_t strategy_id)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        idmap_[td_id] = strategy_id;
        ridmap_[strategy_id] = td_id;
        const auto it = inflight_.find(strategy_id);
        if (it != inflight_.end())
        {
            it->second.td_id = td_id;
        }
    }


    uint64_t order_ledger_t::translate(const uint64_t td_id) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = idmap_.find(td_id);
        return it == idmap_.end() ? 0 : it->second;
    }


    bool order_ledger_t::rget(const uint64_t strategy_id, uint64_t& td_id) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = ridmap_.find(strategy_id);
        if (it == ridmap_.end())
        {
            return false;
        }
        td_id = it->second;
        return true;
    }


    void order_ledger_t::clean(const uint64_t td_id)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = idmap_.find(td_id);
        if (it == idmap_.end())
        {
            return;
        }
        ridmap_.erase(it->second);
        idmap_.erase(it);
        inflight_.erase(it->second);
    }


    order_result_t order_ledger_t::result_for(const uint64_t strategy_id) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto it = inflight_.find(strategy_id);
        return it == inflight_.end() ? order_result_t{} : it->second.result;
    }


    std::size_t order_ledger_t::tracked_order_count() const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return inflight_.size();
    }


    bool order_ledger_t::has_tracked_order(const uint64_t strategy_id) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return inflight_.find(strategy_id) != inflight_.end();
    }


    self_trade_view_t order_ledger_t::build_self_trade_view(const std::string& contract) const
    {
        self_trade_view_t view;
        for (const auto& entry : inflight_)
        {
            const inflight_order_t& record = entry.second;
            if (record.result.done() || record.contract != contract)
            {
                continue;
            }

            const int64_t remain = record.result.remain_volume();
            if (remain == 0)
            {
                continue;
            }

            const double price = record.place_order.price();
            if (remain > 0)
            {
                if (!view.has_buy || price > view.best_buy)
                {
                    view.best_buy = price;
                }
                view.has_buy = true;
            }
            else
            {
                if (!view.has_sell || price < view.best_sell)
                {
                    view.best_sell = price;
                }
                view.has_sell = true;
            }
        }
        return view;
    }


    position_snapshot_t order_ledger_t::snapshot(const position_t& position)
    {
        position_snapshot_t result;
        result.bought_yesterday = position.bought_yesterday;
        result.shorten_yesterday = position.shorten_yesterday;
        result.bought = position.bought;
        result.shorten = position.shorten;
        result.buying = position.buying;
        result.shorting = position.shorting;
        result.selling_yesterday = position.selling_yesterday;
        result.covering_yesterday = position.covering_yesterday;
        result.selling = position.selling;
        result.covering = position.covering;
        result.margin_price = position.margin_price;
        result.margin_cost = position.margin_cost;
        result.already_open = position.already_open;
        return result;
    }


    double order_ledger_t::total_margin_cost() const
    {
        double total = 0;
        for (const auto& entry : positions_)
        {
            total += entry.second.margin_cost;
        }
        return total;
    }


    double order_ledger_t::calc_margin_cost(const std::string& contract, const position_t& position) const
    {
        const auto    it = config_.contract2margin.find(contract);
        const double  rate = it == config_.contract2margin.end() ? 0.0 : it->second;
        const int64_t buy = position.bought_yesterday + position.bought + position.buying;
        const int64_t short_side = std::abs(position.shorten_yesterday + position.shorten + position.shorting);
        const int64_t exposure = std::max(buy, short_side);
        return rate * static_cast<double>(exposure) * position.margin_price
            * static_cast<double>(symbol_parser_t::get_multiplier(contract));
    }


    void order_ledger_t::add_processing(position_t& position, const place_order_t::direction_t direction, const int64_t volume, const bool undo)
    {
        const int64_t signed_volume = undo ? -volume : volume;
        switch (direction)
        {
            case place_order_t::OPEN:
                if (volume > 0) 
                    position.buying += signed_volume;
                else 
                    position.shorting += signed_volume;
                break;

            case place_order_t::CLOSE_TODAY:
                if (volume > 0) 
                    position.covering += signed_volume;
                else 
                    position.selling += signed_volume;
                break;

            case place_order_t::CLOSE_YESTERDAY:
                if (volume > 0) 
                    position.covering_yesterday += signed_volume;
                else 
                    position.selling_yesterday += signed_volume;
                break;

            default:
                break;
        }
    }
    } // namespace trade
} // namespace ploutus
