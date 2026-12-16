/*
 * 2026 Hvate
 * All rights reserved.
 *
 * margin_book_t.cpp — 账户保证金：预算、保证金率、占用计算、资金快照与盘中资金对账。
 */

#include "margin_book_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <algorithm>

namespace ploutus
{
    namespace trade
    {
    namespace
    {
        // 盘中资金对账：risk.conf 没配 capital_check_tolerance 时的相对容差；容差至少 1 元，避开取整误差
        constexpr double k_default_capital_check_tolerance = 0.05;
        constexpr double k_min_capital_check_tolerance = 1.0;
    } // namespace

        using utils::symbol_parser_t;

        void margin_book_t::reload(const risk_config_t& config)
        {
            budget_ = config.total_margin;
            budget_from_conf_ = budget_ > 0;
            capital_check_seconds_ = std::max(0, config.capital_check_seconds);
            capital_check_tolerance_ = config.capital_check_tolerance > 0.0 ? config.capital_check_tolerance : k_default_capital_check_tolerance;
            // 整表替换：从 risk.conf 删掉的条目，重载后回到默认值
            rates_ = config.margin_rate;

            PLOUTUS_LOGI("{}[margin] budget source={} total_margin={:.2f}", tag_, budget_from_conf_ ? "risk.conf" : "ctp_capital_snapshot", budget_);
            for (const auto& [contract, rate] : rates_)
            {
                PLOUTUS_LOGI("{}[margin] rate contract={} rate={} multiplier={}", tag_, contract, rate, symbol_parser_t::get_multiplier(contract));
            }

            PLOUTUS_LOGI("{}[capital_check] config interval_seconds={} tolerance={}", tag_, capital_check_seconds_, capital_check_tolerance_);
        }

        void margin_book_t::adjust_budget(const long diff)
        {
            budget_ += diff;
            PLOUTUS_LOGI("{}[margin] budget adjusted diff={} budget={:.2f}", tag_, diff, budget_);
        }

        double margin_book_t::rate(const std::string& contract) const
        {
            const auto it = rates_.find(contract);
            return it == rates_.end() ? -1.0 : it->second;
        }

        double margin_book_t::contract_cost(const std::string& contract, const position_snapshot_t& position) const
        {
            return contract_margin_cost(position, rate(contract), symbol_parser_t::get_multiplier(contract));
        }

        double margin_book_t::total(const std::map<std::string, position_snapshot_t>& positions)
        {
            double sum = 0;
            for (const auto& entry : positions)
            {
                sum += entry.second.margin_cost;
            }
            return sum;
        }

        double margin_book_t::fill_margin(const std::string& contract, const int64_t volume, const double price, bool& valued) const
        {
            const double contract_rate = rate(contract);
            const double multiplier = symbol_parser_t::get_multiplier(contract);
            valued = std::isfinite(contract_rate) && contract_rate >= 0.0 && std::isfinite(multiplier) && multiplier > 0.0;
            return valued ? std::abs(static_cast<double>(volume)) * price * contract_rate * multiplier : 0.0;
        }

        void margin_book_t::apply_capital_snapshot(const protobuf::query_customercapital_t& capital, const double occupied)
        {
            if (capital.info_size() == 0) return;

            const auto& info = capital.info(0);
            const double available = info.availablecapital();
            const double counter_budget = available + occupied;
            if (!budget_from_conf_ && std::isfinite(counter_budget)) budget_ = counter_budget;

            PLOUTUS_LOGI("{}[margin] capital snapshot available={:.2f} ctp_curr_margin={:.2f} ctp_frozen_margin={:.2f} "
                "ctp_commission={:.2f} ctp_frozen_commission={:.2f} ledger_margin={:.2f} budget={:.2f} budget_source={}",
                tag_, available, info.has_currmargin() ? info.currmargin() : NAN, info.frozonmargin(),
                info.has_commission() ? info.commission() : NAN, info.frozoncommission(), occupied,
                budget_, budget_from_conf_ ? "risk.conf" : "CTP");
            if (budget_from_conf_ && std::isfinite(counter_budget) && budget_ > counter_budget)
            {
                PLOUTUS_LOGW("{}[margin] risk.conf total_margin={:.2f} exceeds ctp_available_plus_margin={:.2f}: "
                    "Ts may accept opens that CTP rejects for insufficient funds", tag_, budget_, counter_budget);
            }
        }

        margin_book_t::capital_check_t margin_book_t::check_capital(const protobuf::query_customercapital_t& capital, const double ledger_margin)
        {
            capital_check_t result;
            if (capital.info_size() == 0)
            {
                PLOUTUS_LOGW("{}[capital_check] capital report has no rows", tag_);
                return result;
            }

            const auto& info = capital.info(0);
            const double available = info.has_availablecapital() ? info.availablecapital() : NAN;
            const double headroom = budget_ - ledger_margin;
            // 柜台占用 + 冻结（在途开仓单）对应账本的持仓占用 + 在途预占；不是 CTP 的柜台没有 CurrMargin，跳过这项
            const double ctp_margin = info.has_currmargin() ? info.currmargin() + info.frozonmargin() : NAN;
            const double margin_diff = ledger_margin - ctp_margin;
            const double commission = info.has_commission() ? info.commission() : NAN;
            const double commission_delta = commission - last_ctp_commission_;
            last_ctp_commission_ = commission;

            PLOUTUS_LOGI("{}[capital_check] available={:.2f} ctp_margin={:.2f} ctp_curr_margin={:.2f} ctp_frozen_margin={:.2f} "
                "ledger_margin={:.2f} margin_diff={:.2f} budget={:.2f} ledger_headroom={:.2f} ctp_commission={:.2f} "
                "ctp_commission_delta={:.2f}", tag_, available, ctp_margin, info.has_currmargin() ? info.currmargin() : NAN,
                info.frozonmargin(), ledger_margin, margin_diff, budget_, headroom, commission, commission_delta);

            const double ratio = capital_check_tolerance_;
            const double margin_tolerance = std::max(k_min_capital_check_tolerance, ratio * std::max(std::abs(ctp_margin), std::abs(ledger_margin)));
            const bool margin_mismatch = std::isfinite(margin_diff) && std::abs(margin_diff) > margin_tolerance;
            margin_mismatch_streak_ = margin_mismatch ? margin_mismatch_streak_ + 1 : 0;
            if (margin_mismatch_streak_ >= 2)
            {
                PLOUTUS_LOGW("{}[capital_check] ledger margin differs from ctp ledger_margin={:.2f} ctp_margin={:.2f} "
                    "diff={:.2f} tolerance={:.2f} checks={}", tag_, ledger_margin, ctp_margin, margin_diff,
                    margin_tolerance, margin_mismatch_streak_);
            }

            const double headroom_tolerance = std::max(k_min_capital_check_tolerance, ratio * std::abs(budget_));
            const bool headroom_shortfall = std::isfinite(available) && headroom > available + headroom_tolerance;
            headroom_shortfall_streak_ = headroom_shortfall ? headroom_shortfall_streak_ + 1 : 0;
            if (headroom_shortfall_streak_ >= 2)
            {
                PLOUTUS_LOGW("{}[capital_check] ledger headroom exceeds ctp available ledger_headroom={:.2f} available={:.2f} "
                    "tolerance={:.2f} checks={}: Ts may accept opens that CTP rejects for insufficient funds", tag_,
                    headroom, available, headroom_tolerance, headroom_shortfall_streak_);
            }

            result.checked = true;
            result.ledger_margin = ledger_margin;
            result.ctp_margin = ctp_margin;
            result.margin_tolerance = margin_tolerance;
            result.margin_mismatch_checks = margin_mismatch_streak_;
            result.ledger_headroom = headroom;
            result.available = available;
            result.headroom_shortfall_checks = headroom_shortfall_streak_;
            return result;
        }
    } // namespace trade
} // namespace ploutus
