/*
 * 2026 Hvate
 * All rights reserved.
 *
 * risk_config_t.cpp — risk.conf 解析。
 */

#include "risk_config_t.h"

#include "conf/conf_t.h"
#include "ploutus/log/logger_t.h"


namespace ploutus
{
    namespace trade
    {
    namespace
    {
        const char* const k_log_tag = "[risk_config]";

        // 按品种 port 配的 map，键换成合约
        template <typename T>
        std::map<std::string, T> by_contract(const json::element_t& risk, const char* key, const json::element_t& symbol)
        {
            std::map<std::string, T> result;
            const json::result_t table = risk[key];
            if (!json::is_object(table)) return result;

            for (const auto& port : json::member_names(table))
            {
                result[json::as_string(symbol[port]["contract"])] = static_cast<T>(json::as_double(table[port]));
            }
            return result;
        }

        // 键已经是合约的 map
        std::map<std::string, int64_t> positions(const json::element_t& risk, const char* key)
        {
            std::map<std::string, int64_t> result;
            const json::result_t table = risk[key];
            if (!json::is_object(table)) return result;

            for (const auto& contract : json::member_names(table))
            {
                result[contract] = static_cast<int64_t>(json::as_double(table[contract]));
            }
            return result;
        }
    } // namespace

        bool risk_config_t::has_conf_positions() const
        {
            return !long_yesterday.empty() || !long_today.empty() || !short_yesterday.empty() || !short_today.empty();
        }

        risk_config_t risk_config_t::parse(const json::element_t& risk, const json::element_t& symbol)
        {
            risk_config_t config;
            config.total_margin = json::as_double(risk["total_margin"]);
            config.default_max_size = json::as_int(risk["default_max_size"]);
            config.default_max_net_size = json::as_int(risk["default_max_net_size"]);
            config.capital_check_seconds = json::as_int(risk["capital_check_seconds"]);
            config.capital_check_tolerance = json::as_double(risk["capital_check_tolerance"]);
            config.position_check_seconds = json::as_int(risk["position_check_seconds"]);
            config.default_max_orders = json::as_int(risk["default_max_orders"]);
            config.default_max_cancels = json::as_int(risk["default_max_cancels"]);
            config.max_daily_loss = json::as_double(risk["max_daily_loss"]);

            config.max_size = by_contract<int>(risk, "max_size", symbol);
            config.max_net_size = by_contract<int>(risk, "max_net_size", symbol);
            config.margin_rate = by_contract<double>(risk, "margin", symbol);
            config.close_order = by_contract<int>(risk, "close_order", symbol);
            config.max_orders = by_contract<int>(risk, "max_orders", symbol);
            config.max_cancels = by_contract<int>(risk, "max_cancels", symbol);

            if (json::is_object(symbol))
            {
                for (const auto& port : json::member_names(symbol))
                {
                    const json::result_t entry = symbol[port];
                    if (!json::has(entry, "contract")) continue;

                    const double max_price = json::as_double(entry["max_price"]);
                    const double min_price = json::as_double(entry["min_price"]);
                    if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
                    {
                        config.price_limits[json::as_string(entry["contract"])] = { max_price, min_price };
                    }
                }
            }

            config.long_yesterday = positions(risk, "long_yesterday");
            config.long_today = positions(risk, "long_today");
            config.short_yesterday = positions(risk, "short_yesterday");
            config.short_today = positions(risk, "short_today");
            return config;
        }

        risk_config_t risk_config_t::from_conf()
        {
            const json::element_t risk(conf::conf_t::get("risk"));
            const json::element_t symbol(conf::conf_t::get("symbol"));
            return parse(risk, symbol);
        }

        risk_config_t risk_config_t::from_file(const std::string& path)
        {
            json::document_t risk;
            if (!risk.parse_file(path))
            {
                PLOUTUS_LOGE("{} cannot read risk config file={} error={}", k_log_tag, path, risk.error());
                return {};
            }

            const json::element_t symbol(conf::conf_t::get("symbol"));
            return parse(risk.root(), symbol);
        }
    } // namespace trade
} // namespace ploutus
