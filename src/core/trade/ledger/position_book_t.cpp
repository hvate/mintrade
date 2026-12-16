/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_book_t.cpp — 账户持仓：启动持仓（配置 / 柜台快照）、成交落仓、策略持仓、盘中持仓对账。
 */

#include "position_book_t.h"
#include "ploutus/log/logger_t.h"

#include <algorithm>

namespace ploutus
{
    namespace trade
    {
    namespace
    {
        // 平仓成交后按剩余手数比例释放持仓保证金；反向穿过 0 时保证金未知
        void release_position_margin(const int64_t previous, const int64_t remaining, double& margin, bool& known)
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

        int64_t long_of(const position_snapshot_t& position) { return position.bought + position.bought_yesterday; }
        int64_t short_of(const position_snapshot_t& position) { return position.shorten + position.shorten_yesterday; }
    } // namespace

        position_book_t::reported_map_t position_book_t::aggregate(const protobuf::query_position_t& position)
        {
            reported_map_t result;
            for (int i = 0; i < position.info_size(); ++i)
            {
                const auto& info = position.info(i);
                if (info.contract().empty()) continue;

                auto& entry = result[info.contract()];
                entry.rate_by_money = std::max(entry.rate_by_money, info.marginratebymoney());
                entry.rate_by_volume = std::max(entry.rate_by_volume, info.marginratebyvolume());
                auto& reported = entry.position;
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
            }
            return result;
        }

        const position_book_t::position_t* position_book_t::find(const std::string& contract) const
        {
            const auto it = positions_.find(contract);
            return it == positions_.end() ? nullptr : &it->second;
        }

        void position_book_t::restore_from_conf(const risk_config_t& config)
        {
            const auto restore = [this](const char* key, const std::map<std::string, int64_t>& values,
                                        int64_t position_t::*quantity, bool position_t::*margin_known)
            {
                // 多头 ≥ 0、空头 ≤ 0；空头写成正数会和 CTP 永远对不上，该合约保证金未知，开仓全被拒
                const bool is_short = quantity == &position_t::shorten || quantity == &position_t::shorten_yesterday;
                for (const auto& [contract, restored] : values)
                {
                    auto& position = positions_[contract];
                    if (is_short ? restored > 0 : restored < 0)
                    {
                        PLOUTUS_LOGW("{} risk.conf {} {} = {}: {} positions must be {} 0 (e.g. {}); "
                            "this position will never match CTP and opening orders on {} will be rejected (EXCEED_MARGIN)",
                            tag_, key, contract, restored, is_short ? "short" : "long", is_short ? "<=" : ">=",
                            -restored, contract);
                    }

                    if (position.*quantity != restored)
                    {
                        position.*quantity = restored;
                        position.*margin_known = false;
                    }
                }
            };
            restore("short_today", config.short_today, &position_t::shorten, &position_t::short_margin_known);
            restore("long_today", config.long_today, &position_t::bought, &position_t::long_margin_known);
            restore("long_yesterday", config.long_yesterday, &position_t::bought_yesterday, &position_t::long_margin_known);
            restore("short_yesterday", config.short_yesterday, &position_t::shorten_yesterday, &position_t::short_margin_known);

            from_conf_ = config.has_conf_positions();
            if (from_conf_) PLOUTUS_LOGI("{} position quantities come from risk.conf; the CTP position snapshot will not override them", tag_);

            for (auto& [contract, position] : positions_)
            {
                if (long_of(position) == 0)
                {
                    position.long_margin = 0.0;
                    position.long_margin_known = true;
                }

                if (short_of(position) == 0)
                {
                    position.short_margin = 0.0;
                    position.short_margin_known = true;
                }
            }
        }

        void position_book_t::apply_snapshot(const reported_map_t& reported)
        {
            for (const auto& entry : reported)
            {
                positions_.try_emplace(entry.first);
            }

            static const reported_t k_empty;
            for (auto& [contract, current] : positions_)
            {
                const auto it = reported.find(contract);
                const auto& counter = it == reported.end() ? k_empty.position : it->second.position;
                if (!from_conf_)
                {
                    current.bought_yesterday = counter.bought_yesterday;
                    current.shorten_yesterday = counter.shorten_yesterday;
                    current.bought = counter.bought;
                    current.shorten = counter.shorten;
                }

                current.long_margin = counter.long_margin;
                current.short_margin = counter.short_margin;
                current.long_margin_known = counter.long_margin_known && long_of(current) == long_of(counter);
                current.short_margin_known = counter.short_margin_known && short_of(current) == short_of(counter);
            }
        }

        position_book_t::position_t& position_book_t::apply_fill(const std::string& contract, const place_order_t::direction_t direction,
            const bool buy, const int64_t filled, const int64_t completed, const double fill_margin, const bool valued, const double order_price)
        {
            auto& position = positions_[contract];
            const auto previous_long = long_of(position);
            const auto previous_short = short_of(position);
            switch (direction)
            {
                case place_order_t::OPEN:
                {
                    // 成交沿用该笔委托的预占口径，撤销的数量只从在途占用扣除
                    const double released_open_notional = static_cast<double>(completed) * order_price;
                    auto& pending = buy ? position.buying : position.shorting;
                    auto& pending_value = buy ? position.buying_value : position.shorting_value;
                    (buy ? position.bought : position.shorten) += filled;
                    (buy ? position.long_margin : position.short_margin) += fill_margin;
                    (buy ? position.long_margin_known : position.short_margin_known) &= filled == 0 || valued;
                    pending -= completed;
                    pending_value = pending == 0 ? 0.0 : pending_value - (buy ? released_open_notional : -released_open_notional);
                    break;
                }

                case place_order_t::CLOSE_TODAY:
                    (buy ? position.shorten : position.bought) += filled;
                    (buy ? position.covering : position.selling) -= completed;
                    break;

                case place_order_t::CLOSE_YESTERDAY:
                    (buy ? position.shorten_yesterday : position.bought_yesterday) += filled;
                    (buy ? position.covering_yesterday : position.selling_yesterday) -= completed;
                    break;

                default:
                    // 规则链已把 CLOSE 落成 CLOSE_TODAY / CLOSE_YESTERDAY
                    break;
            }

            if (direction != place_order_t::OPEN && filled != 0)
            {
                const auto remaining_long = long_of(position);
                const auto remaining_short = short_of(position);
                if (remaining_long != previous_long) release_position_margin(previous_long, remaining_long, position.long_margin, position.long_margin_known);

                if (remaining_short != previous_short) release_position_margin(previous_short, remaining_short, position.short_margin, position.short_margin_known);
            }
            return position;
        }

        position_book_t::check_t position_book_t::check(const reported_map_t& reported)
        {
            check_t result;
            result.checked = true;

            // 比对账本和柜台任一方有持仓的合约
            std::map<std::string, std::pair<const position_t*, const position_t*>> contracts;
            for (const auto& [contract, position] : positions_)
            {
                if (long_of(position) != 0 || short_of(position) != 0) contracts[contract].first = &position;
            }

            for (const auto& [contract, entry] : reported)
            {
                if (long_of(entry.position) != 0 || short_of(entry.position) != 0) contracts[contract].second = &entry.position;
            }

            std::map<std::string, int> streak;
            for (const auto& [contract, pair] : contracts)
            {
                check_t::mismatch_t row;
                row.contract = contract;
                if (pair.first)
                {
                    row.ledger_long = long_of(*pair.first);
                    row.ledger_short = short_of(*pair.first);
                }

                if (pair.second)
                {
                    row.counter_long = long_of(*pair.second);
                    row.counter_short = short_of(*pair.second);
                }

                const bool match = row.ledger_long == row.counter_long && row.ledger_short == row.counter_short;
                PLOUTUS_LOGI("{}[position_check] contract={} ledger_long={} ledger_short={} counter_long={} counter_short={} match={}",
                    tag_, contract, row.ledger_long, row.ledger_short, row.counter_long, row.counter_short, match);
                if (match) continue;

                const auto previous = mismatch_streak_.find(contract);
                row.checks = (previous == mismatch_streak_.end() ? 0 : previous->second) + 1;
                streak[contract] = row.checks;
                if (row.checks < k_mismatch_checks) continue;

                PLOUTUS_LOGW("{}[position_check] ledger position differs from counter contract={} ledger_long={} ledger_short={} "
                    "counter_long={} counter_short={} checks={}", tag_, contract, row.ledger_long, row.ledger_short,
                    row.counter_long, row.counter_short, row.checks);
                result.mismatches.push_back(std::move(row));
            }

            // 这次对上的合约连续次数清零
            mismatch_streak_.swap(streak);
            result.contracts = contracts.size();
            return result;
        }

        strategy_position_state_t position_book_t::strategy_position(const uint64_t owner, const std::string& contract) const
        {
            const auto owner_it = strategy_positions_.find(owner);
            if (owner_it == strategy_positions_.end()) return strategy_position_state_t{};

            const auto contract_it = owner_it->second.find(contract);
            return contract_it == owner_it->second.end() ? strategy_position_state_t{} : contract_it->second;
        }

        void position_book_t::set_strategy_position(const uint64_t owner, const std::string& contract, const strategy_position_state_t& state)
        {
            strategy_positions_[owner][contract] = state;
        }

        void position_book_t::apply_strategy_fill(const uint64_t owner, const std::string& contract, const int64_t delta, const double price)
        {
            auto& strategy = strategy_positions_[owner][contract];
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
    } // namespace trade
} // namespace ploutus
