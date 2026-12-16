/*
 * 2026 Hvate
 * All rights reserved.
 *
 * account_guard_t.cpp — Ts 账户级关卡：报单 / 撤单笔数、当日亏损熔断、停止交易。
 */

#include "account_guard_t.h"

#include "ploutus/log/logger_t.h"

#include <cstdio>
#include <algorithm>

namespace ploutus
{
    namespace trade
    {
        using ploutus::protobuf::order_result_t;
        using ploutus::protobuf::query_customercapital_t;

        account_guard_t::account_guard_t(const risk_config_t& config)
          : config_(config)
        {
        }

        void account_guard_t::set_log_name(const std::string& name)
        {
            tag_ = ploutus::log::instance_tag("account_guard", name);
        }

        void account_guard_t::reload(const risk_config_t& config)
        {
            config_ = config;
            pnl_unsupported_logged_ = false;
        }

        int64_t account_guard_t::limit_of(const std::map<std::string, int>& by_contract, const int fallback,
                                          const std::string& contract)
        {
            const auto found = by_contract.find(contract);
            return found != by_contract.end() ? found->second : fallback;
        }

        order_result_t::reject_reason_t account_guard_t::check(const std::string& contract, const bool opens,
                                                               const std::size_t exchange_orders) const
        {
            if (halted_ && opens) return order_result_t::TRADING_HALTED;

            const counters_t used = counters(contract);
            const int64_t max_orders = limit_of(config_.max_orders, config_.default_max_orders, contract);
            if (max_orders > 0 && used.orders + static_cast<int64_t>(exchange_orders) > max_orders) return order_result_t::EXCEED_ORDER_LIMIT;

            const int64_t max_cancels = limit_of(config_.max_cancels, config_.default_max_cancels, contract);
            if (max_cancels > 0 && used.cancels >= max_cancels) return order_result_t::EXCEED_CANCEL_LIMIT;
            return order_result_t::NO_ERROR;
        }

        void account_guard_t::count_order(const std::string& contract)
        {
            ++counters_[contract].orders;
        }

        void account_guard_t::count_cancel(const std::string& contract)
        {
            auto& used = counters_[contract];
            ++used.cancels;
            const int64_t max_cancels = limit_of(config_.max_cancels, config_.default_max_cancels, contract);
            if (max_cancels > 0 && used.cancels == max_cancels)
            {
                PLOUTUS_LOGE("{} cancel count reached limit, new orders on this contract are rejected contract={} "
                    "cancels={} max_cancels={}", tag_, contract, used.cancels, max_cancels);
            }
        }

        void account_guard_t::restore(const std::map<std::string, counters_t>& counters)
        {
            for (const auto& entry : counters)
            {
                auto& used = counters_[entry.first];
                used.orders = std::max(used.orders, entry.second.orders);
                used.cancels = std::max(used.cancels, entry.second.cancels);
            }
        }

        void account_guard_t::start_trading_day(const std::map<std::string, counters_t>& counters)
        {
            counters_ = counters;
            daily_pnl_.reset();
        }

        account_guard_t::counters_t account_guard_t::counters(const std::string& contract) const
        {
            const auto found = counters_.find(contract);
            return found != counters_.end() ? found->second : counters_t{};
        }

        bool account_guard_t::on_capital(const query_customercapital_t& capital)
        {
            bool reported = false;
            double pnl = 0.0;
            for (const auto& info : capital.info())
            {
                if (!info.has_close_profit() || !info.has_position_profit()) continue;
                reported = true;
                pnl += info.close_profit() + info.position_profit() - info.commission();
            }

            if (!reported)
            {
                if (config_.max_daily_loss > 0.0 && !pnl_unsupported_logged_)
                {
                    pnl_unsupported_logged_ = true;
                    PLOUTUS_LOGW("{} max_daily_loss is set but the Td does not report close/position profit, "
                        "daily loss limit is not checked max_daily_loss={}", tag_, config_.max_daily_loss);
                }
                return false;
            }

            daily_pnl_ = pnl;
            if (config_.max_daily_loss <= 0.0 || pnl > -config_.max_daily_loss) return false;
            char reason[128];
            std::snprintf(reason, sizeof(reason), "daily loss limit reached pnl=%.2f max_daily_loss=%.2f", pnl,
                config_.max_daily_loss);
            return halt(reason);
        }

        bool account_guard_t::halt(const std::string& reason)
        {
            if (halted_) return false;
            halted_ = true;
            halt_reason_ = reason;
            return true;
        }

        bool account_guard_t::resume()
        {
            if (!halted_) return false;
            halted_ = false;
            halt_reason_.clear();
            return true;
        }

        account_guard_t::status_t account_guard_t::status() const
        {
            status_t out;
            out.halted = halted_;
            out.halt_reason = halt_reason_;
            out.daily_pnl = daily_pnl_;
            out.counters = counters_;
            return out;
        }
    } // namespace trade
} // namespace ploutus
