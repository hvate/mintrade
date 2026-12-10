/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t.cpp — 唯一账本实现
 */

#include "order_ledger_t.h"

#include <algorithm>
#include <cmath>

namespace
{
    void release_position_margin(int64_t previous, int64_t remaining, double& margin, bool& known)
    {
        if (remaining == 0)
        {
            margin = 0.0;
            known = true;
        }
        else if (previous != 0 && (previous > 0) == (remaining > 0))
        {
            margin *= static_cast<double>(remaining) / static_cast<double>(previous);
        }
        else
        {
            known = false;
        }
    }
} // namespace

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
            risk_limits_.margin_budget = risk_parser_t::get_double_param("total_margin");
            capital_from_conf_ = risk_limits_.margin_budget > 0;
            risk_limits_.default_max_size = risk_parser_t::get_int_param("default_max_size");
            risk_limits_.default_max_net_size = risk_parser_t::get_int_param("default_max_net_size");

            risk_limits_.margin_rate_by_contract.clear();
            for (const auto& [symbol, value] : risk_parser_t::get_map_param("margin"))
            {
                risk_limits_.margin_rate_by_contract[symbol_parser_t::get_contract(symbol)] = value;
            }

            for (const auto& [symbol, value] : risk_parser_t::get_map_param("max_size"))
            {
                risk_limits_.max_position_by_contract[symbol_parser_t::get_contract(symbol)] = static_cast<int>(value);
            }

            for (const auto& [symbol, value] : risk_parser_t::get_map_param("max_net_size"))
            {
                risk_limits_.max_net_position_by_contract[symbol_parser_t::get_contract(symbol)] = static_cast<int>(value);
            }

            for (const auto& [symbol, value] : risk_parser_t::get_map_param("close_order"))
            {
                risk_limits_.close_policy_by_contract[symbol_parser_t::get_contract(symbol)] = static_cast<int>(value);
            }

            risk_limits_.max_price_by_contract.clear();
            risk_limits_.min_price_by_contract.clear();
            const conf_t::json_t symbol_root(conf_t::get("symbol"));
            for (const auto& member : symbol_root.getMemberNames())
            {
                const auto& sym = symbol_root[member];
                if (!sym.isMember("contract"))
                {
                    continue;
                }

                const auto contract = sym["contract"].asString();
                const double max_price = sym["max_price"].asDouble();
                const double min_price = sym["min_price"].asDouble();
                if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
                {
                    risk_limits_.max_price_by_contract[contract] = max_price;
                    risk_limits_.min_price_by_contract[contract] = min_price;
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
            const auto restore = [this](const char* key, int64_t position_t::*quantity, bool position_t::*margin_known)
            {
                for (const auto& [contract, value] : risk_parser_t::get_map_param(key))
                {
                    auto& position = positions_[contract];
                    const auto restored = static_cast<int64_t>(value);
                    if (position.*quantity != restored)
                    {
                        position.*quantity = restored;
                        position.*margin_known = false;
                    }
                }
            };
            restore("short_today", &position_t::shorten, &position_t::short_margin_known);
            restore("long_today", &position_t::bought, &position_t::long_margin_known);
            restore("long_yesterday", &position_t::bought_yesterday, &position_t::long_margin_known);
            restore("short_yesterday", &position_t::shorten_yesterday, &position_t::short_margin_known);

            positions_from_conf_ = !risk_parser_t::get_map_param("long_yesterday").empty()
                || !risk_parser_t::get_map_param("short_yesterday").empty()
                || !risk_parser_t::get_map_param("long_today").empty()
                || !risk_parser_t::get_map_param("short_today").empty();

            for (auto& [contract, position] : positions_)
            {
                if (position.bought == 0 && position.bought_yesterday == 0)
                {
                    position.long_margin = 0.0;
                    position.long_margin_known = true;
                }

                if (position.shorten == 0 && position.shorten_yesterday == 0)
                {
                    position.short_margin = 0.0;
                    position.short_margin_known = true;
                }

                position.margin_cost = calc_margin_cost(contract, position);
            }
        }


        void order_ledger_t::reset_margin(const long diff)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            risk_limits_.margin_budget += diff;
        }


        void order_ledger_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
            {
                risk_limits_.max_price_by_contract[contract] = max_price;
                risk_limits_.min_price_by_contract[contract] = min_price;
            }
            else
            {
                risk_limits_.max_price_by_contract.erase(contract);
                risk_limits_.min_price_by_contract.erase(contract);
            }
        }


        ledger_view_t order_ledger_t::view(const std::string& contract) const
        {
            ledger_view_t result;
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = positions_.find(contract);
            if (it != positions_.end())
            {
                result.pos = it->second;
            }
            result.margin_budget = risk_limits_.margin_budget;
            result.total_margin_cost = total_margin_cost();

            result.margin_rate = margin_rate(contract);
            result.multiplier = symbol_parser_t::get_multiplier(contract);

            const auto max_size = risk_limits_.max_position_by_contract.find(contract);
            result.max_size = max_size == risk_limits_.max_position_by_contract.end()
                ? risk_limits_.default_max_size : max_size->second;
            const auto max_net = risk_limits_.max_net_position_by_contract.find(contract);
            result.max_net_size = max_net == risk_limits_.max_net_position_by_contract.end()
                ? risk_limits_.default_max_net_size : max_net->second;

            const auto close_order = risk_limits_.close_policy_by_contract.find(contract);
            result.close_policy = close_order == risk_limits_.close_policy_by_contract.end()
                ? close_policy_t::margin_short_yesterday_first : static_cast<close_policy_t>(close_order->second);
            result.allow_close_today = allow_close_today_;

            const auto max_px = risk_limits_.max_price_by_contract.find(contract);
            const auto min_px = risk_limits_.min_price_by_contract.find(contract);
            if (max_px != risk_limits_.max_price_by_contract.end() && min_px != risk_limits_.min_price_by_contract.end())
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
            const auto it = order_owners_.find(key);
            if (it != order_owners_.end())
            {
                const auto existing = it->second.receptor.lock();
                if (existing == receptor)
                {
                    return it->second.id;
                }
            }
            const uint64_t id = next_owner_id_++;
            order_owners_[key] = order_owner_t{ id, receptor };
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
            for (const auto& entry : inflight_orders_)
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
            auto& record = inflight_orders_[id];
            record.ts_id = id;
            record.owner_id = owner;
            record.contract = order.contract();
            record.direction = decision.direction();
            record.original_volume = order.volume();
            record.place_order = order;
            record.result = initial_result;

            auto& position = positions_[order.contract()];
            reserve_order_volume(position, decision.direction(), order.volume());
            if (decision.direction() == place_order_t::OPEN)
            {
                position.already_open = true;
                const double value = order.price() * static_cast<double>(order.volume());
                if (order.volume() > 0)
                {
                    position.buying_value += value;
                }
                else
                {
                    position.shorting_value -= value;
                }
            }
            position.margin_cost = calc_margin_cost(order.contract(), position);
        }


        std::optional<order_result_t> order_ledger_t::apply_report(uint64_t ts_id, const order_result_t& incoming)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = inflight_orders_.find(ts_id);
            if (it == inflight_orders_.end())
            {
                return std::nullopt;
            }

            auto& record = it->second;
            if (incoming.status() == order_result_t::CANCEL_REJECTED)
            {
                // 撤单拒绝只发布通知，订单状态保留已确认的累计量。
                auto notification = record.result;
                notification.set_local_id(ts_id);
                notification.set_status(order_result_t::CANCEL_REJECTED);
                notification.set_timestamp(incoming.timestamp());
                notification.set_volume(0);
                notification.set_cancel(0);
                return notification;
            }

            order_result_t result = incoming;
            result.set_local_id(ts_id);
            if (result.exchange_id().empty() && !record.result.exchange_id().empty())
            {
                result.set_exchange_id(record.result.exchange_id());
            }

            // 启动挂单快照可能把本 Ts 自己的委托也当成外部挂单记下，拿到交易所编号后标记为非外部
            if (!result.exchange_id().empty())
            {
                auto& external = external_orders_[external_order_key(record.contract, result.exchange_id())];
                external.contract = record.contract;
                external.live = false;
                external.own = true;
            }

            if (!result.has_avg_filled_px() && (record.last_known_avg_px > 0.0 || record.result.has_avg_filled_px()))
            {
                result.set_avg_filled_px(record.last_known_avg_px > 0.0
                    ? record.last_known_avg_px : record.result.avg_filled_px());
            }

            const auto original = record.original_volume;
            const auto filled = result.filled_volume();
            const auto canceled = result.cancel_volume();
            if (original == 0
                || (original > 0 && (filled < record.result.filled_volume() || filled > original))
                || (original < 0 && (filled > record.result.filled_volume() || filled < original)))
            {
                return std::nullopt;
            }

            const auto unfilled_after_report = original - filled;
            if ((original > 0 && (canceled < record.result.cancel_volume() || canceled > unfilled_after_report))
                || (original < 0 && (canceled > record.result.cancel_volume() || canceled < unfilled_after_report))
                || result.remain_volume() != unfilled_after_report - canceled
                || (result.done() && result.remain_volume() != 0))
            {
                return std::nullopt;
            }

            const int64_t filled_volume_delta = filled - record.result.filled_volume();
            const int64_t canceled_volume_delta = canceled - record.result.cancel_volume();
            result.set_volume(filled_volume_delta);
            result.set_cancel(canceled_volume_delta);
            auto& position = positions_[record.contract];
            const auto previous_long = position.bought + position.bought_yesterday;
            const auto previous_short = position.shorten + position.shorten_yesterday;
            // 正值表示买单，平仓时对应买入平空。
            const int64_t signed_order_volume = original;
            const int64_t completed_volume_delta = filled_volume_delta + canceled_volume_delta;

            if (signed_order_volume != 0)
            {
                switch (record.direction)
                {
                    case place_order_t::OPEN:
                    {
                        const double released_open_notional = static_cast<double>(completed_volume_delta) * record.place_order.price();
                        // 成交沿用该笔委托的预占口径，撤销的数量只从在途占用扣除。
                        const double rate = margin_rate(record.contract);
                        const double multiplier = symbol_parser_t::get_multiplier(record.contract);
                        const bool can_value = std::isfinite(rate) && rate >= 0.0
                            && std::isfinite(multiplier) && multiplier > 0.0;
                        const double filled_margin = can_value
                            ? std::abs(static_cast<double>(filled_volume_delta)) * record.place_order.price() * rate * multiplier : 0.0;
                        if (signed_order_volume > 0)
                        {
                            position.bought += filled_volume_delta;
                            position.long_margin += filled_margin;
                            position.long_margin_known &= filled_volume_delta == 0 || can_value;
                            position.buying -= completed_volume_delta;
                            position.buying_value = position.buying == 0 ? 0.0 : position.buying_value - released_open_notional;
                        }
                        else
                        {
                            position.shorten += filled_volume_delta;
                            position.short_margin += filled_margin;
                            position.short_margin_known &= filled_volume_delta == 0 || can_value;
                            position.shorting -= completed_volume_delta;
                            position.shorting_value = position.shorting == 0 ? 0.0 : position.shorting_value + released_open_notional;
                        }
                    }
                        break;

                    case place_order_t::CLOSE_TODAY:
                    {
                        if (signed_order_volume > 0)
                        {
                            position.shorten += filled_volume_delta;
                            position.covering -= completed_volume_delta;
                        }
                        else
                        {
                            position.bought += filled_volume_delta;
                            position.selling -= completed_volume_delta;
                        }
                    }
                        break;

                    case place_order_t::CLOSE_YESTERDAY:
                    {
                        if (signed_order_volume > 0)
                        {
                            position.shorten_yesterday += filled_volume_delta;
                            position.covering_yesterday -= completed_volume_delta;
                        }
                        else
                        {
                            position.bought_yesterday += filled_volume_delta;
                            position.selling_yesterday -= completed_volume_delta;
                        }
                    }
                        break;

                    default:
                        // 规则链已把 CLOSE 落成 CLOSE_TODAY / CLOSE_YESTERDAY
                        break;
                }
            }

            if (record.direction != place_order_t::OPEN && filled_volume_delta != 0)
            {
                const auto remaining_long = position.bought + position.bought_yesterday;
                const auto remaining_short = position.shorten + position.shorten_yesterday;
                if (remaining_long != previous_long)
                {
                    release_position_margin(previous_long, remaining_long, position.long_margin, position.long_margin_known);
                }

                if (remaining_short != previous_short)
                {
                    release_position_margin(previous_short, remaining_short, position.short_margin, position.short_margin_known);
                }
            }

            position.margin_cost = calc_margin_cost(record.contract, position);

            if (filled_volume_delta != 0 && record.owner_id != 0)
            {
                auto& strategy = strategy_positions_[record.owner_id][record.contract];
                const double fill_price = result.price() > 0.0 ? result.price() : result.avg_filled_px();

                if (strategy.volume == 0)
                {
                    strategy.volume = filled_volume_delta;
                    strategy.avg_filled_price = fill_price;
                }
                else if ((filled_volume_delta > 0 && strategy.volume > 0) || (filled_volume_delta < 0 && strategy.volume < 0))
                {
                    strategy.avg_filled_price = (strategy.avg_filled_price * strategy.volume
                        + fill_price * filled_volume_delta) / (strategy.volume + filled_volume_delta);
                    strategy.volume += filled_volume_delta;
                }
                else
                {
                    strategy.volume += filled_volume_delta;
                    if (strategy.volume == 0)
                    {
                        strategy.avg_filled_price = NAN;
                    }
                    else if ((strategy.volume > 0 && filled_volume_delta > 0) || (strategy.volume < 0 && filled_volume_delta < 0))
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
            return result;
        }


        void order_ledger_t::apply_position_snapshot(const query_position_t& position)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            std::map<std::string, position_t> snapshot;
            for (int i = 0; i < position.info_size(); ++i)
            {
                const auto& info = position.info(i);
                if (info.contract().empty())
                {
                    continue;
                }

                auto& reported = snapshot[info.contract()];
                const auto today = info.todayposition();
                const auto yesterday = info.has_position() ? info.position() - today : info.ydposition();
                reported.bought_yesterday += std::max<int64_t>(0, yesterday);
                reported.shorten_yesterday += std::min<int64_t>(0, yesterday);
                reported.bought += std::max<int64_t>(0, today);
                reported.shorten += std::min<int64_t>(0, today);
                const bool known = info.has_usemargin() && std::isfinite(info.usemargin()) && info.usemargin() >= 0.0;
                if (today + yesterday > 0)
                {
                    reported.long_margin_known &= known;
                    reported.long_margin += known ? info.usemargin() : 0.0;
                }
                else if (today + yesterday < 0)
                {
                    reported.short_margin_known &= known;
                    reported.short_margin += known ? info.usemargin() : 0.0;
                }
                positions_.try_emplace(info.contract());
            }

            for (auto& [contract, current] : positions_)
            {
                const auto& reported = snapshot[contract];
                if (!positions_from_conf_)
                {
                    current.bought_yesterday = reported.bought_yesterday;
                    current.shorten_yesterday = reported.shorten_yesterday;
                    current.bought = reported.bought;
                    current.shorten = reported.shorten;
                }

                current.long_margin = reported.long_margin;
                current.short_margin = reported.short_margin;
                current.long_margin_known = reported.long_margin_known
                    && current.bought + current.bought_yesterday == reported.bought + reported.bought_yesterday;
                current.short_margin_known = reported.short_margin_known
                    && current.shorten + current.shorten_yesterday == reported.shorten + reported.shorten_yesterday;
                current.margin_cost = calc_margin_cost(contract, current);
            }
        }


        void order_ledger_t::apply_capital_snapshot(const query_customercapital_t& capital)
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
            const double occupied = total_margin_cost();
            const double available = capital.info(0).availablecapital();
            const double budget = available + occupied;
            if (std::isfinite(budget))
            {
                risk_limits_.margin_budget = budget;
            }
        }


        bool order_ledger_t::bind_ids(uint64_t td_id, uint64_t ts_id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto order = inflight_orders_.find(ts_id);
            if (order == inflight_orders_.end())
            {
                return false;
            }

            const auto existing_strategy = ts_ids_by_td_id_.find(td_id);
            const auto existing_td = td_ids_by_ts_id_.find(ts_id);
            if ((existing_strategy != ts_ids_by_td_id_.end() && existing_strategy->second != ts_id)
                || (existing_td != td_ids_by_ts_id_.end() && existing_td->second != td_id))
            {
                return false;
            }

            ts_ids_by_td_id_[td_id] = ts_id;
            td_ids_by_ts_id_[ts_id] = td_id;
            order->second.td_id = td_id;
            return true;
        }


        uint64_t order_ledger_t::find_ts_id(const uint64_t td_id) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = ts_ids_by_td_id_.find(td_id);
            return it == ts_ids_by_td_id_.end() ? 0 : it->second;
        }


        bool order_ledger_t::find_td_id(const uint64_t ts_id, uint64_t& td_id) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = td_ids_by_ts_id_.find(ts_id);
            if (it == td_ids_by_ts_id_.end())
            {
                return false;
            }
            td_id = it->second;
            return true;
        }


        void order_ledger_t::remove_order(uint64_t ts_id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            erase_order_no_lock(ts_id);
        }

        void order_ledger_t::erase_order_no_lock(uint64_t ts_id)
        {
            const auto td_order = td_ids_by_ts_id_.find(ts_id);
            if (td_order != td_ids_by_ts_id_.end())
            {
                ts_ids_by_td_id_.erase(td_order->second);
                td_ids_by_ts_id_.erase(td_order);
            }
            inflight_orders_.erase(ts_id);
        }


        order_result_t order_ledger_t::order_result(const uint64_t ts_id) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = inflight_orders_.find(ts_id);
            return it == inflight_orders_.end() ? order_result_t{} : it->second.result;
        }


        bool order_ledger_t::has_order(const uint64_t ts_id) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return inflight_orders_.find(ts_id) != inflight_orders_.end();
        }


        std::string order_ledger_t::external_order_key(const std::string& contract, const std::string& exchange_id)
        {
            return contract + "|" + exchange_id;
        }


        void order_ledger_t::apply_external_order(const std::string& contract, const std::string& exchange_id,
            const double price, const int64_t remain_volume, const bool done, const bool from_snapshot)
        {
            if (contract.empty() || exchange_id.empty())
            {
                return;
            }

            std::unique_lock<std::mutex> lock(mutex_);
            const auto key = external_order_key(contract, exchange_id);
            const auto it = external_orders_.find(key);
            if (from_snapshot && it != external_orders_.end())
            {
                return;
            }

            if (it != external_orders_.end() && it->second.own)
            {
                return;
            }

            auto& record = external_orders_[key];
            record.contract = contract;
            record.price = price;
            record.remain_volume = remain_volume;
            record.live = !done && remain_volume != 0;
        }


        void order_ledger_t::mark_own_order(const std::string& contract, const std::string& exchange_id)
        {
            if (contract.empty() || exchange_id.empty())
            {
                return;
            }

            std::unique_lock<std::mutex> lock(mutex_);
            auto& external = external_orders_[external_order_key(contract, exchange_id)];
            external.contract = contract;
            external.live = false;
            external.own = true;
        }


        void order_ledger_t::adopt_order(const uint64_t id, const place_order_t& order, const order_result_t& current, const uint64_t owner)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto& record = inflight_orders_[id];
            record.ts_id = id;
            record.owner_id = owner;
            record.contract = order.contract();
            record.direction = order.direction();
            record.original_volume = order.volume();
            record.place_order = order;
            record.result = current;
            if (current.filled_volume() != 0 && current.has_avg_filled_px())
            {
                record.last_known_avg_px = current.avg_filled_px();
            }

            const int64_t remain = current.remain_volume();
            auto& position = positions_[order.contract()];
            reserve_order_volume(position, order.direction(), remain);
            if (order.direction() == place_order_t::OPEN)
            {
                position.already_open = true;
                const double value = order.price() * static_cast<double>(remain);
                if (remain > 0)
                {
                    position.buying_value += value;
                }
                else
                {
                    position.shorting_value -= value;
                }
            }
            position.margin_cost = calc_margin_cost(order.contract(), position);
        }


        void order_ledger_t::set_order_owner(const uint64_t id, const uint64_t owner)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = inflight_orders_.find(id);
            if (it != inflight_orders_.end())
            {
                it->second.owner_id = owner;
            }
        }


        void order_ledger_t::set_strategy_position(const uint64_t owner, const std::string& contract, const strategy_position_state_t& state)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            strategy_positions_[owner][contract] = state;
        }


        std::size_t order_ledger_t::live_external_order_count() const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return static_cast<std::size_t>(std::count_if(external_orders_.begin(), external_orders_.end(),
                [](const auto& entry) { return entry.second.live; }));
        }


        self_trade_view_t order_ledger_t::build_self_trade_view(const std::string& contract) const
        {
            self_trade_view_t view;
            const auto add = [&view](const double price, const int64_t remain)
            {
                if (remain > 0)
                {
                    if (!view.has_buy || price > view.best_buy)
                    {
                        view.best_buy = price;
                    }
                    view.has_buy = true;
                }
                else if (remain < 0)
                {
                    if (!view.has_sell || price < view.best_sell)
                    {
                        view.best_sell = price;
                    }
                    view.has_sell = true;
                }
            };

            for (const auto& entry : external_orders_)
            {
                const external_order_t& record = entry.second;
                if (record.live && record.contract == contract)
                {
                    add(record.price, record.remain_volume);
                }
            }

            for (const auto& entry : inflight_orders_)
            {
                const inflight_order_t& record = entry.second;
                if (!record.result.done() && record.contract == contract)
                {
                    add(record.place_order.price(), record.result.remain_volume());
                }
            }
            return view;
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


        double order_ledger_t::margin_rate(const std::string& contract) const
        {
            const auto rate = risk_limits_.margin_rate_by_contract.find(contract);
            return rate == risk_limits_.margin_rate_by_contract.end() ? -1.0 : rate->second;
        }

        double order_ledger_t::calc_margin_cost(const std::string& contract, const position_t& position) const
        {
            return contract_margin_cost(position, margin_rate(contract), symbol_parser_t::get_multiplier(contract));
        }


        void order_ledger_t::reserve_order_volume(position_t& position, place_order_t::direction_t direction, int64_t volume)
        {
            switch (direction)
            {
                case place_order_t::OPEN:
                    if (volume > 0)
                        position.buying += volume;
                    else
                        position.shorting += volume;
                    break;

                case place_order_t::CLOSE_TODAY:
                    if (volume > 0)
                        position.covering += volume;
                    else
                        position.selling += volume;
                    break;

                case place_order_t::CLOSE_YESTERDAY:
                    if (volume > 0)
                        position.covering_yesterday += volume;
                    else
                        position.selling_yesterday += volume;
                    break;

                default:
                    break;
            }
        }
    } // namespace trade
} // namespace ploutus
