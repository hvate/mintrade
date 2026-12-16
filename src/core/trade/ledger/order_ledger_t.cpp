/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t.cpp — 唯一账本实现：在途订单与原子清算，持仓和保证金分别交给 position_book_t / margin_book_t。
 */

#include "order_ledger_t.h"
#include "types/market_data_t.h"
#include "ploutus/log/logger_t.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace ploutus
{
    namespace trade
    {
    namespace
    {
        template <typename T>
        T find_or(const std::map<std::string, T>& values, const std::string& key, const T fallback)
        {
            const auto it = values.find(key);
            return it == values.end() ? fallback : it->second;
        }

        // risk.conf 没配 close_order 的合约用这个平仓顺序
        constexpr int k_default_close_order = static_cast<int>(close_policy_t::margin_short_yesterday_first);
    } // namespace

        order_ledger_t::order_ledger_t(const bool allow_close_today, const risk_config_t& config, const std::string& log_name)
          : tag_(ploutus::log::instance_tag("order_ledger", log_name)), allow_close_today_(allow_close_today)
        {
            positions_.set_log_tag(tag_);
            margin_.set_log_tag(tag_);
            reload_config(config);
            reload_position(config);
        }

        void order_ledger_t::reload_config(const risk_config_t& config)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const risk_limits_t previous = risk_limits_;
            risk_limits_.default_max_size = config.default_max_size;
            risk_limits_.default_max_net_size = config.default_max_net_size;
            risk_limits_.position_check_seconds = std::max(0, config.position_check_seconds);

            // 整表替换：从 risk.conf 删掉的条目，重载后回到默认值
            risk_limits_.max_position_by_contract = config.max_size;
            risk_limits_.max_net_position_by_contract = config.max_net_size;
            risk_limits_.close_policy_by_contract = config.close_order;
            risk_limits_.price_limit_by_contract = config.price_limits;

            margin_.reload(config);
            for (auto& [contract, position] : positions_.positions())
            {
                refresh_margin_cost(contract, position);
            }

            PLOUTUS_LOGI("{}[position_check] config interval_seconds={}", tag_, risk_limits_.position_check_seconds);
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
            PLOUTUS_LOGI("{}[limit] defaults default_max_size={} default_max_net_size={} default_close_order={}", tag_,
                current.default_max_size, current.default_max_net_size, k_default_close_order);
            if (previous && previous->default_max_size != current.default_max_size)
            {
                PLOUTUS_LOGI("{}[limit] default changed field=default_max_size from={} to={}", tag_,
                    previous->default_max_size, current.default_max_size);
            }

            if (previous && previous->default_max_net_size != current.default_max_net_size)
            {
                PLOUTUS_LOGI("{}[limit] default changed field=default_max_net_size from={} to={}", tag_,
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
            if (previous) collect(*previous);

            for (const auto& entry : positions_.positions())
            {
                contracts.insert(entry.first);
            }

            const auto log_change = [this](const std::string& contract, const char* field, int from, int to, bool removed)
            {
                if (from == to) return;

                if (removed)
                {
                    PLOUTUS_LOGW("{}[limit] conf entry removed, default applies contract={} field={} from={} to={}",
                        tag_, contract, field, from, to);
                    return;
                }
                PLOUTUS_LOGI("{}[limit] changed contract={} field={} from={} to={}", tag_, contract, field, from, to);
            };

            for (const auto& contract : contracts)
            {
                const auto now = effective_limits(current, contract);
                std::string from_default;
                for (const auto& [from_conf, field] : { std::pair<bool, const char*>{ now.max_size_from_conf, "max_size" },
                                                        std::pair<bool, const char*>{ now.max_net_size_from_conf, "max_net_size" },
                                                        std::pair<bool, const char*>{ now.close_order_from_conf, "close_order" } })
                {
                    if (from_conf) continue;

                    if (!from_default.empty()) from_default += ',';
                    from_default += field;
                }
                PLOUTUS_LOGI("{}[limit] effective contract={} max_size={} max_net_size={} close_order={} from_default={}",
                    tag_, contract, now.max_size, now.max_net_size, now.close_order,
                    from_default.empty() ? std::string("none") : from_default);

                if (!previous) continue;

                const auto before = effective_limits(*previous, contract);
                log_change(contract, "max_size", before.max_size, now.max_size,
                    before.max_size_from_conf && !now.max_size_from_conf);
                log_change(contract, "max_net_size", before.max_net_size, now.max_net_size,
                    before.max_net_size_from_conf && !now.max_net_size_from_conf);
                log_change(contract, "close_order", before.close_order, now.close_order,
                    before.close_order_from_conf && !now.close_order_from_conf);
            }
        }


        void order_ledger_t::reload_position(const risk_config_t& config)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            positions_.restore_from_conf(config);
            for (auto& [contract, position] : positions_.positions())
            {
                refresh_margin_cost(contract, position);
            }
        }


        void order_ledger_t::reset_margin(const long diff)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            margin_.adjust_budget(diff);
        }


        void order_ledger_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (!types::valid_price_limits(max_price, min_price))
            {
                if (market_price_limits_.erase(contract)) PLOUTUS_LOGW("{}[price_limit] contract={} invalid limits {}-{}, use configured ones", tag_, contract, min_price, max_price);
                return;
            }

            auto& limit = market_price_limits_[contract];
            if (limit.max_price == max_price && limit.min_price == min_price) return;

            PLOUTUS_LOGI("{}[price_limit] contract={} {}-{} -> {}-{}", tag_, contract, limit.min_price, limit.max_price, min_price, max_price);
            limit.max_price = max_price;
            limit.min_price = min_price;
        }


        ledger_view_t order_ledger_t::view(const std::string& contract) const
        {
            ledger_view_t result;
            std::unique_lock<std::mutex> lock(mutex_);
            if (const auto* position = positions_.find(contract)) result.pos = *position;
            result.margin_budget = margin_.budget();
            result.total_margin_cost = total_margin_cost();

            result.margin_rate = margin_.rate(contract);
            result.multiplier = symbol_parser_t::get_multiplier(contract);

            const auto limits = effective_limits(risk_limits_, contract);
            result.max_size = limits.max_size;
            result.max_net_size = limits.max_net_size;
            result.close_policy = static_cast<close_policy_t>(limits.close_order);
            result.allow_close_today = allow_close_today_;

            // 行情给的当日涨跌停优先，没有时用配置里的
            const risk_config_t::price_limit_t* limit = nullptr;
            if (const auto market = market_price_limits_.find(contract); market != market_price_limits_.end())
            {
                limit = &market->second;
            }
            else if (const auto conf = risk_limits_.price_limit_by_contract.find(contract); conf != risk_limits_.price_limit_by_contract.end())
            {
                limit = &conf->second;
            }

            if (limit)
            {
                result.max_price = limit->max_price;
                result.min_price = limit->min_price;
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
                if (existing == receptor) return it->second.id;
            }
            const uint64_t id = next_owner_id_++;
            order_owners_[key] = order_owner_t{ id, receptor };
            return id;
        }


        strategy_position_state_t order_ledger_t::strategy_position(const uint64_t owner, const std::string& contract) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return positions_.strategy_position(owner, contract);
        }


        int64_t order_ledger_t::strategy_inflight_volume(const uint64_t owner, const std::string& contract) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            int64_t volume = 0;
            for (const auto& entry : inflight_orders_)
            {
                const inflight_order_t& record = entry.second;
                if (!record.result.done() && record.owner_id == owner && record.contract == contract) volume += record.result.remain_volume();
            }
            return volume;
        }


        void order_ledger_t::place(const uint64_t id, const decision_t& decision,
            const place_order_t& order, const order_result_t& initial_result,
            const uint64_t owner)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const double contract_before = positions_.at(order.contract()).margin_cost;
            const double total_before = total_margin_cost();
            const auto& position = track_order_no_lock(id, owner, decision.direction(), order, initial_result, order.volume());

            // 平仓单不占保证金，只记开仓单；同一合约多空取大，这笔的保证金不一定全部加到合约占用上
            if (decision.direction() == place_order_t::OPEN)
            {
                const double rate = margin_.rate(order.contract());
                const double multiplier = symbol_parser_t::get_multiplier(order.contract());
                PLOUTUS_LOGI("{}[margin] reserve ts_id={} contract={} volume={} price={} rate={} multiplier={} "
                    "order_margin={:.2f} contract_margin={:.2f}->{:.2f} total_margin={:.2f}->{:.2f} budget={:.2f}",
                    tag_, id, order.contract(), order.volume(), order.price(), rate, multiplier,
                    std::abs(static_cast<double>(order.volume())) * order.price() * rate * multiplier,
                    contract_before, position.margin_cost, total_before, total_before - contract_before + position.margin_cost,
                    margin_.budget());
            }
        }


        std::optional<order_result_t> order_ledger_t::apply_report(uint64_t ts_id, const order_result_t& incoming)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = inflight_orders_.find(ts_id);
            if (it == inflight_orders_.end()) return std::nullopt;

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
            // 策略按 logical_id 认领第一条回报；Td 不一定回传，以下单请求为准
            if (record.place_order.has_logical_id()) result.set_logical_id(record.place_order.logical_id());

            if (result.exchange_id().empty() && !record.result.exchange_id().empty()) result.set_exchange_id(record.result.exchange_id());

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
            const position_t before = positions_.at(record.contract);
            const double total_before = total_margin_cost();
            const bool buy = original > 0;   // 买单；平仓时对应买入平空
            bool valued = true;
            const double fill_margin = record.direction == place_order_t::OPEN
                ? margin_.fill_margin(record.contract, filled_volume_delta, record.place_order.price(), valued) : 0.0;
            auto& position = positions_.apply_fill(record.contract, record.direction, buy, filled_volume_delta,
                filled_volume_delta + canceled_volume_delta, fill_margin, valued, record.place_order.price());
            refresh_margin_cost(record.contract, position);

            const double fill_price = result.price() > 0.0 ? result.price() : result.avg_filled_px();
            if (filled_volume_delta != 0 || canceled_volume_delta != 0)
            {
                // 开仓成交按委托价记保证金（与预占同口径）；平仓按剩余手数比例释放
                PLOUTUS_LOGI("{}[margin] update ts_id={} contract={} direction={} filled={} canceled={} order_price={} "
                    "fill_price={} long_margin={:.2f}->{:.2f} short_margin={:.2f}->{:.2f} contract_margin={:.2f}->{:.2f} "
                    "total_margin={:.2f}->{:.2f} budget={:.2f} margin_known={}",
                    tag_, ts_id, record.contract, place_order_t::direction_t_Name(record.direction),
                    filled_volume_delta, canceled_volume_delta, record.place_order.price(), fill_price,
                    before.long_margin, position.long_margin, before.short_margin, position.short_margin,
                    before.margin_cost, position.margin_cost, total_before, total_before - before.margin_cost + position.margin_cost,
                    margin_.budget(), position.long_margin_known && position.short_margin_known);
            }

            if (filled_volume_delta != 0 && record.owner_id != 0)
            {
                positions_.apply_strategy_fill(record.owner_id, record.contract, filled_volume_delta, fill_price);
            }

            if (result.filled_volume() != 0) record.last_known_avg_px = result.avg_filled_px();
            record.result = result;
            return result;
        }


        void order_ledger_t::apply_position_snapshot(const query_position_t& position)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto reported = position_book_t::aggregate(position);
            positions_.apply_snapshot(reported);

            static const position_book_t::reported_t k_empty;
            for (auto& [contract, current] : positions_.positions())
            {
                refresh_margin_cost(contract, current);
                const auto it = reported.find(contract);
                log_position_against_snapshot(contract, current, it == reported.end() ? k_empty : it->second);
            }
            PLOUTUS_LOGI("{}[margin] position snapshot applied rows={} quantities_from={} total_margin={:.2f} budget={:.2f}",
                tag_, position.info_size(), positions_.from_conf() ? "risk.conf" : "CTP", total_margin_cost(), margin_.budget());
        }


        // 账本与 CTP 持仓对照：有持仓的合约打一行；对不上、保证金未知、保证金率比 CTP 低时 WARN
        void order_ledger_t::log_position_against_snapshot(const std::string& contract, const position_t& current,
                                                           const position_book_t::reported_t& counter) const
        {
            const auto& reported = counter.position;
            const bool long_match = current.bought + current.bought_yesterday == reported.bought + reported.bought_yesterday;
            const bool short_match = current.shorten + current.shorten_yesterday == reported.shorten + reported.shorten_yesterday;
            const bool flat = current.bought == 0 && current.bought_yesterday == 0 && current.shorten == 0 && current.shorten_yesterday == 0
                && reported.bought == 0 && reported.bought_yesterday == 0 && reported.shorten == 0 && reported.shorten_yesterday == 0;
            if (flat) return;

            const double rate = margin_.rate(contract);
            PLOUTUS_LOGI("{}[margin] position contract={} ledger long_yd/td={}/{} short_yd/td={}/{} ctp long_yd/td={}/{} short_yd/td={}/{} "
                "ctp_use_margin long={:.2f} short={:.2f} contract_margin={:.2f} rate={} ctp_rate_by_money={} ctp_rate_by_volume={}",
                tag_, contract, current.bought_yesterday, current.bought, current.shorten_yesterday, current.shorten,
                reported.bought_yesterday, reported.bought, reported.shorten_yesterday, reported.shorten,
                current.long_margin, current.short_margin, current.margin_cost, rate, counter.rate_by_money, counter.rate_by_volume);

            if (!long_match || !short_match)
            {
                PLOUTUS_LOGW("{} position {} from risk.conf does not match CTP on the {} side: its margin is unknown, "
                    "opening orders on {} will be rejected (EXCEED_MARGIN); remove the position entries from risk.conf to use CTP positions",
                    tag_, contract, !long_match && !short_match ? "long and short" : (!long_match ? "long" : "short"), contract);
            }
            else if (!current.long_margin_known || !current.short_margin_known)
            {
                PLOUTUS_LOGW("{} position {} CTP reported no usable margin (long_known={} short_known={}): "
                    "opening orders on {} will be rejected (EXCEED_MARGIN)",
                    tag_, contract, current.long_margin_known, current.short_margin_known, contract);
            }

            if (rate < 0.0)
            {
                PLOUTUS_LOGW("{}[margin] no margin rate for {} in risk.conf: opening orders on it will be rejected (EXCEED_MARGIN)",
                    tag_, contract);
            }
            else if (counter.rate_by_money > 0.0 && rate < counter.rate_by_money - 1e-9)
            {
                PLOUTUS_LOGW("{}[margin] risk.conf rate={} for {} is below CTP rate_by_money={}: "
                    "the ledger underestimates the margin of new opens", tag_, rate, contract, counter.rate_by_money);
            }
        }


        void order_ledger_t::apply_capital_snapshot(const query_customercapital_t& capital)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            margin_.apply_capital_snapshot(capital, total_margin_cost());
        }


        order_ledger_t::capital_check_t order_ledger_t::check_capital(const query_customercapital_t& capital)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return margin_.check_capital(capital, total_margin_cost());
        }


        int order_ledger_t::capital_check_seconds() const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return margin_.capital_check_seconds();
        }


        order_ledger_t::position_check_t order_ledger_t::check_positions(const query_position_t& position)
        {
            if (position.has_succeed() && !position.succeed()) return position_check_t{};

            std::unique_lock<std::mutex> lock(mutex_);
            return positions_.check(position_book_t::aggregate(position));
        }


        int order_ledger_t::position_check_seconds() const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return risk_limits_.position_check_seconds;
        }


        ledger_state_t order_ledger_t::state() const
        {
            ledger_state_t result;
            std::unique_lock<std::mutex> lock(mutex_);
            for (const auto& [contract, position] : positions_.positions())
            {
                const bool idle = position.bought == 0 && position.bought_yesterday == 0 && position.shorten == 0 && position.shorten_yesterday == 0
                    && position.buying == 0 && position.shorting == 0 && position.selling == 0 && position.selling_yesterday == 0
                    && position.covering == 0 && position.covering_yesterday == 0 && position.margin_cost == 0.0;
                if (idle) continue;

                result.contracts.push_back(ledger_state_t::contract_t{ contract, position, margin_.rate(contract) });
            }
            result.margin_budget = margin_.budget();
            result.total_margin = total_margin_cost();
            result.budget_from_conf = margin_.budget_from_conf();
            result.positions_from_conf = positions_.from_conf();
            result.inflight_orders = inflight_orders_.size();
            result.live_external_orders = static_cast<std::size_t>(std::count_if(external_orders_.begin(), external_orders_.end(),
                [](const auto& entry) { return entry.second.live; }));
            return result;
        }


        bool order_ledger_t::bind_ids(uint64_t td_id, uint64_t ts_id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto order = inflight_orders_.find(ts_id);
            if (order == inflight_orders_.end()) return false;

            // 0 不是柜台单号（CTP OrderRef 从 1 起），不绑定，也不挡这条回报
            if (td_id == 0) return true;

            auto& bound = order->second.td_id;
            if (bound != 0) return bound == td_id;   // 每条回报都会来绑一次，已绑定的只核对

            // 一次查找：没有就插入，有就看是不是本单
            const auto existing = ts_ids_by_td_id_.emplace(td_id, ts_id);
            if (!existing.second && existing.first->second != ts_id) return false;

            bound = td_id;
            return true;
        }


        bool order_ledger_t::find_td_id(const uint64_t ts_id, uint64_t& td_id) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = inflight_orders_.find(ts_id);
            if (it == inflight_orders_.end() || it->second.td_id == 0) return false;

            td_id = it->second.td_id;
            return true;
        }


        void order_ledger_t::remove_order(uint64_t ts_id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            erase_order_no_lock(ts_id);
        }

        void order_ledger_t::erase_order_no_lock(uint64_t ts_id)
        {
            const auto order = inflight_orders_.find(ts_id);
            if (order == inflight_orders_.end()) return;

            if (order->second.td_id != 0)
            {
                const auto bound = ts_ids_by_td_id_.find(order->second.td_id);
                if (bound != ts_ids_by_td_id_.end() && bound->second == ts_id) ts_ids_by_td_id_.erase(bound);
            }
            inflight_orders_.erase(order);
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
            if (contract.empty() || exchange_id.empty()) return;

            std::unique_lock<std::mutex> lock(mutex_);
            const auto key = external_order_key(contract, exchange_id);
            const auto it = external_orders_.find(key);
            if (from_snapshot && it != external_orders_.end()) return;

            if (it != external_orders_.end() && it->second.own) return;

            auto& record = external_orders_[key];
            record.contract = contract;
            record.price = price;
            record.remain_volume = remain_volume;
            record.live = !done && remain_volume != 0;
        }


        void order_ledger_t::mark_own_order(const std::string& contract, const std::string& exchange_id)
        {
            if (contract.empty() || exchange_id.empty()) return;

            std::unique_lock<std::mutex> lock(mutex_);
            mark_own_order_no_lock(contract, exchange_id);
        }


        void order_ledger_t::mark_own_order_no_lock(const std::string& contract, const std::string& exchange_id)
        {
            if (exchange_id.empty()) return;

            auto& external = external_orders_[external_order_key(contract, exchange_id)];
            external.contract = contract;
            external.live = false;
            external.own = true;
        }


        void order_ledger_t::adopt_order(const uint64_t id, const place_order_t& order, const order_result_t& current, const uint64_t owner)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            track_order_no_lock(id, owner, order.direction(), order, current, current.remain_volume());
            if (current.filled_volume() != 0 && current.has_avg_filled_px()) inflight_orders_[id].last_known_avg_px = current.avg_filled_px();
        }


        void order_ledger_t::set_order_owner(const uint64_t id, const uint64_t owner)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = inflight_orders_.find(id);
            if (it != inflight_orders_.end()) it->second.owner_id = owner;
        }


        void order_ledger_t::set_strategy_position(const uint64_t owner, const std::string& contract, const strategy_position_state_t& state)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            positions_.set_strategy_position(owner, contract, state);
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
                    if (!view.has_buy || price > view.best_buy) view.best_buy = price;
                    view.has_buy = true;
                }
                else if (remain < 0)
                {
                    if (!view.has_sell || price < view.best_sell) view.best_sell = price;
                    view.has_sell = true;
                }
            };

            for (const auto& entry : external_orders_)
            {
                const external_order_t& record = entry.second;
                if (record.live && record.contract == contract) add(record.price, record.remain_volume);
            }

            for (const auto& entry : inflight_orders_)
            {
                const inflight_order_t& record = entry.second;
                if (!record.result.done() && record.contract == contract) add(record.place_order.price(), record.result.remain_volume());
            }
            return view;
        }


        void order_ledger_t::refresh_margin_cost(const std::string& contract, position_t& position) const
        {
            position.margin_cost = margin_.contract_cost(contract, position);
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

            auto& position = positions_.at(order.contract());
            reserve_order(position, direction, order.price(), reserve_volume);
            if (direction == place_order_t::OPEN) position.already_open = true;
            refresh_margin_cost(order.contract(), position);
            return position;
        }
    } // namespace trade
} // namespace ploutus
