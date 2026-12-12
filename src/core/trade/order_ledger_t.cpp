/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t.cpp — 唯一账本实现
 */

#include "order_ledger_t.h"
#include "ploutus/log/logger_t.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace
{
    const char* const k_log_tag = "[order_ledger]";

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
    namespace
    {
        // risk.conf 里按品种配的 map 参数，键换成合约
        template <typename T>
        std::map<std::string, T> by_contract(const char* key)
        {
            std::map<std::string, T> result;
            for (const auto& [symbol, value] : risk_parser_t::get_map_param(key))
            {
                result[symbol_parser_t::get_contract(symbol)] = static_cast<T>(value);
            }
            return result;
        }

        template <typename T>
        T find_or(const std::map<std::string, T>& values, const std::string& key, const T fallback)
        {
            const auto it = values.find(key);
            return it == values.end() ? fallback : it->second;
        }

        // 盘中资金对账：risk.conf 没配 capital_check_tolerance 时的相对容差；容差至少 1 元，避开取整误差
        constexpr double k_default_capital_check_tolerance = 0.05;
        constexpr double k_min_capital_check_tolerance = 1.0;

        // risk.conf 没配 close_order 的合约用这个平仓顺序
        constexpr int k_default_close_order = static_cast<int>(close_policy_t::margin_short_yesterday_first);

        // 策略持仓按成交增量更新均价：同向加仓加权平均，反向减仓均价不变，穿过 0 时按成交价重新开始
        void apply_strategy_fill(strategy_position_state_t& strategy, const int64_t delta, const double price)
        {
            if (strategy.volume == 0)
            {
                strategy.volume = delta;
                strategy.avg_filled_price = price;
            }
            else if ((delta > 0 && strategy.volume > 0) || (delta < 0 && strategy.volume < 0))
            {
                strategy.avg_filled_price = (strategy.avg_filled_price * strategy.volume + price * delta) / (strategy.volume + delta);
                strategy.volume += delta;
            }
            else
            {
                strategy.volume += delta;
                if (strategy.volume == 0)
                {
                    strategy.avg_filled_price = NAN;
                }
                else if ((strategy.volume > 0 && delta > 0) || (strategy.volume < 0 && delta < 0))
                {
                    strategy.avg_filled_price = price;
                }
            }
        }
    } // namespace

        order_ledger_t::order_ledger_t(const bool allow_close_today)
          : allow_close_today_(allow_close_today)
        {
            reload_config();
            reload_position();
        }

        void order_ledger_t::reload_config()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const risk_limits_t previous = risk_limits_;
            risk_limits_.margin_budget = risk_parser_t::get_double_param("total_margin");
            capital_from_conf_ = risk_limits_.margin_budget > 0;
            risk_limits_.default_max_size = risk_parser_t::get_int_param("default_max_size");
            risk_limits_.default_max_net_size = risk_parser_t::get_int_param("default_max_net_size");
            risk_limits_.capital_check_seconds = std::max(0, risk_parser_t::get_int_param("capital_check_seconds"));
            const double tolerance = risk_parser_t::get_double_param("capital_check_tolerance");
            risk_limits_.capital_check_tolerance = tolerance > 0.0 ? tolerance : k_default_capital_check_tolerance;

            // 整表替换：从 risk.conf 删掉的条目，重载后回到默认值
            risk_limits_.margin_rate_by_contract = by_contract<double>("margin");
            risk_limits_.max_position_by_contract = by_contract<int>("max_size");
            risk_limits_.max_net_position_by_contract = by_contract<int>("max_net_size");
            risk_limits_.close_policy_by_contract = by_contract<int>("close_order");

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

            PLOUTUS_LOGI("{}[margin] budget source={} total_margin={:.2f}", k_log_tag,
                capital_from_conf_ ? "risk.conf" : "ctp_capital_snapshot", risk_limits_.margin_budget);
            for (const auto& [contract, rate] : risk_limits_.margin_rate_by_contract)
            {
                PLOUTUS_LOGI("{}[margin] rate contract={} rate={} multiplier={}", k_log_tag, contract, rate,
                    symbol_parser_t::get_multiplier(contract));
            }

            PLOUTUS_LOGI("{}[capital_check] config interval_seconds={} tolerance={}", k_log_tag,
                risk_limits_.capital_check_seconds, risk_limits_.capital_check_tolerance);
            log_limits_no_lock(limits_loaded_ ? &previous : nullptr);
            limits_loaded_ = true;
        }


        order_ledger_t::effective_limits_t order_ledger_t::effective_limits(const risk_limits_t& limits, const std::string& contract)
        {
            effective_limits_t result;
            result.max_size = find_or(limits.max_position_by_contract, contract, limits.default_max_size);
            result.max_net_size = find_or(limits.max_net_position_by_contract, contract, limits.default_max_net_size);
            result.close_order = find_or(limits.close_policy_by_contract, contract, k_default_close_order);
            result.max_size_from_conf = limits.max_position_by_contract.count(contract) != 0;
            result.max_net_size_from_conf = limits.max_net_position_by_contract.count(contract) != 0;
            result.close_order_from_conf = limits.close_policy_by_contract.count(contract) != 0;
            return result;
        }


        void order_ledger_t::log_limits_no_lock(const risk_limits_t* previous) const
        {
            const auto& current = risk_limits_;
            PLOUTUS_LOGI("{}[limit] defaults default_max_size={} default_max_net_size={} default_close_order={}", k_log_tag,
                current.default_max_size, current.default_max_net_size, k_default_close_order);
            if (previous && previous->default_max_size != current.default_max_size)
            {
                PLOUTUS_LOGI("{}[limit] default changed field=default_max_size from={} to={}", k_log_tag,
                    previous->default_max_size, current.default_max_size);
            }

            if (previous && previous->default_max_net_size != current.default_max_net_size)
            {
                PLOUTUS_LOGI("{}[limit] default changed field=default_max_net_size from={} to={}", k_log_tag,
                    previous->default_max_net_size, current.default_max_net_size);
            }

            // 要打的合约：这次或上次按品种配过的，加上账本里有持仓 / 挂单记录的；其余合约都按默认值
            std::set<std::string> contracts;
            const auto collect = [&contracts](const risk_limits_t& limits)
            {
                for (const auto* table : { &limits.max_position_by_contract, &limits.max_net_position_by_contract,
                                           &limits.close_policy_by_contract })
                {
                    for (const auto& entry : *table)
                    {
                        contracts.insert(entry.first);
                    }
                }
            };
            collect(current);
            if (previous)
            {
                collect(*previous);
            }

            for (const auto& entry : positions_)
            {
                contracts.insert(entry.first);
            }

            const auto log_change = [](const std::string& contract, const char* field, int from, int to, bool removed)
            {
                if (from == to)
                {
                    return;
                }

                if (removed)
                {
                    PLOUTUS_LOGW("{}[limit] conf entry removed, default applies contract={} field={} from={} to={}",
                        k_log_tag, contract, field, from, to);
                    return;
                }
                PLOUTUS_LOGI("{}[limit] changed contract={} field={} from={} to={}", k_log_tag, contract, field, from, to);
            };

            for (const auto& contract : contracts)
            {
                const auto now = effective_limits(current, contract);
                std::string from_default;
                for (const auto& [from_conf, field] : { std::pair<bool, const char*>{ now.max_size_from_conf, "max_size" },
                                                        std::pair<bool, const char*>{ now.max_net_size_from_conf, "max_net_size" },
                                                        std::pair<bool, const char*>{ now.close_order_from_conf, "close_order" } })
                {
                    if (from_conf)
                    {
                        continue;
                    }

                    if (!from_default.empty())
                    {
                        from_default += ',';
                    }
                    from_default += field;
                }
                PLOUTUS_LOGI("{}[limit] effective contract={} max_size={} max_net_size={} close_order={} from_default={}",
                    k_log_tag, contract, now.max_size, now.max_net_size, now.close_order,
                    from_default.empty() ? std::string("none") : from_default);

                if (!previous)
                {
                    continue;
                }

                const auto before = effective_limits(*previous, contract);
                log_change(contract, "max_size", before.max_size, now.max_size,
                    before.max_size_from_conf && !now.max_size_from_conf);
                log_change(contract, "max_net_size", before.max_net_size, now.max_net_size,
                    before.max_net_size_from_conf && !now.max_net_size_from_conf);
                log_change(contract, "close_order", before.close_order, now.close_order,
                    before.close_order_from_conf && !now.close_order_from_conf);
            }
        }


        void order_ledger_t::reload_position()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto restore = [this](const char* key, int64_t position_t::*quantity, bool position_t::*margin_known)
            {
                // 多头 ≥ 0、空头 ≤ 0；空头写成正数会和 CTP 永远对不上，该合约保证金未知，开仓全被拒
                const bool is_short = quantity == &position_t::shorten || quantity == &position_t::shorten_yesterday;
                for (const auto& [contract, value] : risk_parser_t::get_map_param(key))
                {
                    auto& position = positions_[contract];
                    const auto restored = static_cast<int64_t>(value);
                    if (is_short ? restored > 0 : restored < 0)
                    {
                        PLOUTUS_LOGW("{} risk.conf {} {} = {}: {} positions must be {} 0 (e.g. {}); "
                            "this position will never match CTP and opening orders on {} will be rejected (EXCEED_MARGIN)",
                            k_log_tag, key, contract, restored, is_short ? "short" : "long", is_short ? "<=" : ">=",
                            -restored, contract);
                    }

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
            if (positions_from_conf_)
            {
                PLOUTUS_LOGI("{} position quantities come from risk.conf; the CTP position snapshot will not override them", k_log_tag);
            }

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
            PLOUTUS_LOGI("{}[margin] budget adjusted diff={} budget={:.2f}", k_log_tag, diff, risk_limits_.margin_budget);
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

            const auto limits = effective_limits(risk_limits_, contract);
            result.max_size = limits.max_size;
            result.max_net_size = limits.max_net_size;
            result.close_policy = static_cast<close_policy_t>(limits.close_order);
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
            const double contract_before = positions_[order.contract()].margin_cost;
            const double total_before = total_margin_cost();
            const auto& position = track_order_no_lock(id, owner, decision.direction(), order, initial_result, order.volume());

            // 平仓单不占保证金，只记开仓单；同一合约多空取大，这笔的保证金不一定全部加到合约占用上
            if (decision.direction() == place_order_t::OPEN)
            {
                const double rate = margin_rate(order.contract());
                const double multiplier = symbol_parser_t::get_multiplier(order.contract());
                PLOUTUS_LOGI("{}[margin] reserve ts_id={} contract={} volume={} price={} rate={} multiplier={} "
                    "order_margin={:.2f} contract_margin={:.2f}->{:.2f} total_margin={:.2f}->{:.2f} budget={:.2f}",
                    k_log_tag, id, order.contract(), order.volume(), order.price(), rate, multiplier,
                    std::abs(static_cast<double>(order.volume())) * order.price() * rate * multiplier,
                    contract_before, position.margin_cost, total_before, total_before - contract_before + position.margin_cost,
                    risk_limits_.margin_budget);
            }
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
            mark_own_order_no_lock(record.contract, result.exchange_id());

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
            const position_t before = position;
            const auto previous_long = before.bought + before.bought_yesterday;
            const auto previous_short = before.shorten + before.shorten_yesterday;
            const double total_before = total_margin_cost();
            const int64_t completed_volume_delta = filled_volume_delta + canceled_volume_delta;
            const bool buy = original > 0;   // 买单；平仓时对应买入平空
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
                    auto& pending = buy ? position.buying : position.shorting;
                    auto& pending_value = buy ? position.buying_value : position.shorting_value;
                    (buy ? position.bought : position.shorten) += filled_volume_delta;
                    (buy ? position.long_margin : position.short_margin) += filled_margin;
                    (buy ? position.long_margin_known : position.short_margin_known) &= filled_volume_delta == 0 || can_value;
                    pending -= completed_volume_delta;
                    pending_value = pending == 0 ? 0.0 : pending_value - (buy ? released_open_notional : -released_open_notional);
                    break;
                }

                case place_order_t::CLOSE_TODAY:
                    (buy ? position.shorten : position.bought) += filled_volume_delta;
                    (buy ? position.covering : position.selling) -= completed_volume_delta;
                    break;

                case place_order_t::CLOSE_YESTERDAY:
                    (buy ? position.shorten_yesterday : position.bought_yesterday) += filled_volume_delta;
                    (buy ? position.covering_yesterday : position.selling_yesterday) -= completed_volume_delta;
                    break;

                default:
                    // 规则链已把 CLOSE 落成 CLOSE_TODAY / CLOSE_YESTERDAY
                    break;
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

            const double fill_price = result.price() > 0.0 ? result.price() : result.avg_filled_px();
            if (filled_volume_delta != 0 || canceled_volume_delta != 0)
            {
                // 开仓成交按委托价记保证金（与预占同口径）；平仓按剩余手数比例释放
                PLOUTUS_LOGI("{}[margin] update ts_id={} contract={} direction={} filled={} canceled={} order_price={} "
                    "fill_price={} long_margin={:.2f}->{:.2f} short_margin={:.2f}->{:.2f} contract_margin={:.2f}->{:.2f} "
                    "total_margin={:.2f}->{:.2f} budget={:.2f} margin_known={}",
                    k_log_tag, ts_id, record.contract, place_order_t::direction_t_Name(record.direction),
                    filled_volume_delta, canceled_volume_delta, record.place_order.price(), fill_price,
                    before.long_margin, position.long_margin, before.short_margin, position.short_margin,
                    before.margin_cost, position.margin_cost, total_before, total_before - before.margin_cost + position.margin_cost,
                    risk_limits_.margin_budget, position.long_margin_known && position.short_margin_known);
            }

            if (filled_volume_delta != 0 && record.owner_id != 0)
            {
                apply_strategy_fill(strategy_positions_[record.owner_id][record.contract], filled_volume_delta, fill_price);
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
            std::map<std::string, ctp_margin_rate_t> ctp_rates;
            for (int i = 0; i < position.info_size(); ++i)
            {
                const auto& info = position.info(i);
                if (info.contract().empty())
                {
                    continue;
                }

                auto& rate = ctp_rates[info.contract()];
                rate.by_money = std::max(rate.by_money, info.marginratebymoney());
                rate.by_volume = std::max(rate.by_volume, info.marginratebyvolume());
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
                log_position_against_snapshot(contract, current, reported, ctp_rates[contract]);
            }
            PLOUTUS_LOGI("{}[margin] position snapshot applied rows={} quantities_from={} total_margin={:.2f} budget={:.2f}",
                k_log_tag, position.info_size(), positions_from_conf_ ? "risk.conf" : "CTP", total_margin_cost(),
                risk_limits_.margin_budget);
        }


        // 账本与 CTP 持仓对照：有持仓的合约打一行；对不上、保证金未知、保证金率比 CTP 低时 WARN
        void order_ledger_t::log_position_against_snapshot(const std::string& contract, const position_t& current,
                                                           const position_t& reported, const ctp_margin_rate_t& ctp_rate) const
        {
            const bool long_match = current.bought + current.bought_yesterday == reported.bought + reported.bought_yesterday;
            const bool short_match = current.shorten + current.shorten_yesterday == reported.shorten + reported.shorten_yesterday;
            const bool flat = current.bought == 0 && current.bought_yesterday == 0 && current.shorten == 0 && current.shorten_yesterday == 0
                && reported.bought == 0 && reported.bought_yesterday == 0 && reported.shorten == 0 && reported.shorten_yesterday == 0;
            if (flat)
            {
                return;
            }

            const double rate = margin_rate(contract);
            PLOUTUS_LOGI("{}[margin] position contract={} ledger long_yd/td={}/{} short_yd/td={}/{} ctp long_yd/td={}/{} short_yd/td={}/{} "
                "ctp_use_margin long={:.2f} short={:.2f} contract_margin={:.2f} rate={} ctp_rate_by_money={} ctp_rate_by_volume={}",
                k_log_tag, contract, current.bought_yesterday, current.bought, current.shorten_yesterday, current.shorten,
                reported.bought_yesterday, reported.bought, reported.shorten_yesterday, reported.shorten,
                current.long_margin, current.short_margin, current.margin_cost, rate, ctp_rate.by_money, ctp_rate.by_volume);

            if (!long_match || !short_match)
            {
                PLOUTUS_LOGW("{} position {} from risk.conf does not match CTP on the {} side: its margin is unknown, "
                    "opening orders on {} will be rejected (EXCEED_MARGIN); remove the position entries from risk.conf to use CTP positions",
                    k_log_tag, contract, !long_match && !short_match ? "long and short" : (!long_match ? "long" : "short"), contract);
            }
            else if (!current.long_margin_known || !current.short_margin_known)
            {
                PLOUTUS_LOGW("{} position {} CTP reported no usable margin (long_known={} short_known={}): "
                    "opening orders on {} will be rejected (EXCEED_MARGIN)",
                    k_log_tag, contract, current.long_margin_known, current.short_margin_known, contract);
            }

            if (rate < 0.0)
            {
                PLOUTUS_LOGW("{}[margin] no margin rate for {} in risk.conf: opening orders on it will be rejected (EXCEED_MARGIN)",
                    k_log_tag, contract);
            }
            else if (ctp_rate.by_money > 0.0 && rate < ctp_rate.by_money - 1e-9)
            {
                PLOUTUS_LOGW("{}[margin] risk.conf rate={} for {} is below CTP rate_by_money={}: "
                    "the ledger underestimates the margin of new opens", k_log_tag, rate, contract, ctp_rate.by_money);
            }
        }


        void order_ledger_t::apply_capital_snapshot(const query_customercapital_t& capital)
        {
            if (capital.info_size() == 0)
            {
                return;
            }

            std::unique_lock<std::mutex> lock(mutex_);
            const auto& info = capital.info(0);
            const double occupied = total_margin_cost();
            const double available = info.availablecapital();
            const double budget = available + occupied;
            if (!capital_from_conf_ && std::isfinite(budget))
            {
                risk_limits_.margin_budget = budget;
            }

            PLOUTUS_LOGI("{}[margin] capital snapshot available={:.2f} ctp_curr_margin={:.2f} ctp_frozen_margin={:.2f} "
                "ctp_commission={:.2f} ctp_frozen_commission={:.2f} ledger_margin={:.2f} budget={:.2f} budget_source={}",
                k_log_tag, available, info.has_currmargin() ? info.currmargin() : NAN, info.frozonmargin(),
                info.has_commission() ? info.commission() : NAN, info.frozoncommission(), occupied,
                risk_limits_.margin_budget, capital_from_conf_ ? "risk.conf" : "CTP");
            if (capital_from_conf_ && std::isfinite(budget) && risk_limits_.margin_budget > budget)
            {
                PLOUTUS_LOGW("{}[margin] risk.conf total_margin={:.2f} exceeds ctp_available_plus_margin={:.2f}: "
                    "Ts may accept opens that CTP rejects for insufficient funds", k_log_tag, risk_limits_.margin_budget, budget);
            }
        }


        void order_ledger_t::check_capital(const query_customercapital_t& capital)
        {
            if (capital.info_size() == 0)
            {
                PLOUTUS_LOGW("{}[capital_check] capital report has no rows", k_log_tag);
                return;
            }

            std::unique_lock<std::mutex> lock(mutex_);
            const auto& info = capital.info(0);
            const double available = info.has_availablecapital() ? info.availablecapital() : NAN;
            const double ledger_margin = total_margin_cost();
            const double budget = risk_limits_.margin_budget;
            const double headroom = budget - ledger_margin;
            // 柜台占用 + 冻结（在途开仓单）对应账本的持仓占用 + 在途预占；不是 CTP 的柜台没有 CurrMargin，跳过这项
            const double ctp_margin = info.has_currmargin() ? info.currmargin() + info.frozonmargin() : NAN;
            const double margin_diff = ledger_margin - ctp_margin;
            const double commission = info.has_commission() ? info.commission() : NAN;
            const double commission_delta = commission - last_ctp_commission_;
            last_ctp_commission_ = commission;

            PLOUTUS_LOGI("{}[capital_check] available={:.2f} ctp_margin={:.2f} ctp_curr_margin={:.2f} ctp_frozen_margin={:.2f} "
                "ledger_margin={:.2f} margin_diff={:.2f} budget={:.2f} ledger_headroom={:.2f} ctp_commission={:.2f} "
                "ctp_commission_delta={:.2f}", k_log_tag, available, ctp_margin, info.has_currmargin() ? info.currmargin() : NAN,
                info.frozonmargin(), ledger_margin, margin_diff, budget, headroom, commission, commission_delta);

            const double ratio = risk_limits_.capital_check_tolerance;
            const double margin_tolerance = std::max(k_min_capital_check_tolerance,
                ratio * std::max(std::abs(ctp_margin), std::abs(ledger_margin)));
            const bool margin_mismatch = std::isfinite(margin_diff) && std::abs(margin_diff) > margin_tolerance;
            margin_mismatch_streak_ = margin_mismatch ? margin_mismatch_streak_ + 1 : 0;
            if (margin_mismatch_streak_ >= 2)
            {
                PLOUTUS_LOGW("{}[capital_check] ledger margin differs from ctp ledger_margin={:.2f} ctp_margin={:.2f} "
                    "diff={:.2f} tolerance={:.2f} checks={}", k_log_tag, ledger_margin, ctp_margin, margin_diff,
                    margin_tolerance, margin_mismatch_streak_);
            }

            const double headroom_tolerance = std::max(k_min_capital_check_tolerance, ratio * std::abs(budget));
            const bool headroom_shortfall = std::isfinite(available) && headroom > available + headroom_tolerance;
            headroom_shortfall_streak_ = headroom_shortfall ? headroom_shortfall_streak_ + 1 : 0;
            if (headroom_shortfall_streak_ >= 2)
            {
                PLOUTUS_LOGW("{}[capital_check] ledger headroom exceeds ctp available ledger_headroom={:.2f} available={:.2f} "
                    "tolerance={:.2f} checks={}: Ts may accept opens that CTP rejects for insufficient funds", k_log_tag,
                    headroom, available, headroom_tolerance, headroom_shortfall_streak_);
            }
        }


        int order_ledger_t::capital_check_seconds() const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return risk_limits_.capital_check_seconds;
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
            mark_own_order_no_lock(contract, exchange_id);
        }


        void order_ledger_t::mark_own_order_no_lock(const std::string& contract, const std::string& exchange_id)
        {
            if (exchange_id.empty())
            {
                return;
            }

            auto& external = external_orders_[external_order_key(contract, exchange_id)];
            external.contract = contract;
            external.live = false;
            external.own = true;
        }


        void order_ledger_t::adopt_order(const uint64_t id, const place_order_t& order, const order_result_t& current, const uint64_t owner)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            track_order_no_lock(id, owner, order.direction(), order, current, current.remain_volume());
            if (current.filled_volume() != 0 && current.has_avg_filled_px())
            {
                inflight_orders_[id].last_known_avg_px = current.avg_filled_px();
            }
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
            return find_or(risk_limits_.margin_rate_by_contract, contract, -1.0);
        }

        double order_ledger_t::calc_margin_cost(const std::string& contract, const position_t& position) const
        {
            return contract_margin_cost(position, margin_rate(contract), symbol_parser_t::get_multiplier(contract));
        }


        order_ledger_t::position_t& order_ledger_t::track_order_no_lock(const uint64_t id, const uint64_t owner,
            const place_order_t::direction_t direction, const place_order_t& order, const order_result_t& result,
            const int64_t reserve_volume)
        {
            auto& record = inflight_orders_[id];
            record.ts_id = id;
            record.owner_id = owner;
            record.contract = order.contract();
            record.direction = direction;
            record.original_volume = order.volume();
            record.place_order = order;
            record.result = result;

            auto& position = positions_[order.contract()];
            reserve_order(position, direction, order.price(), reserve_volume);
            if (direction == place_order_t::OPEN)
            {
                position.already_open = true;
            }
            position.margin_cost = calc_margin_cost(order.contract(), position);
            return position;
        }
    } // namespace trade
} // namespace ploutus
