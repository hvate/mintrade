/*
 * 2026 Hvate
 * All rights reserved.
 *
 * risk_config_t.cpp — risk.conf 解析。
 */

#include "risk_config_t.h"

#include "conf/conf_t.h"
#include "ploutus/log/logger_t.h"

#include <fstream>

namespace ploutus
{
    namespace trade
    {
    namespace
    {
        const char* const k_log_tag = "[risk_config]";

        // 按品种 port 配的 map，键换成合约
        template <typename T>
        std::map<std::string, T> by_contract(const Json::Value& risk, const char* key, const Json::Value& symbol)
        {
            std::map<std::string, T> result;
            const Json::Value& table = risk[key];
            if (!table.isObject())
            {
                return result;
            }

            for (const auto& port : table.getMemberNames())
            {
                result[symbol[port]["contract"].asString()] = static_cast<T>(table[port].asDouble());
            }
            return result;
        }

        // 键已经是合约的 map
        std::map<std::string, int64_t> positions(const Json::Value& risk, const char* key)
        {
            std::map<std::string, int64_t> result;
            const Json::Value& table = risk[key];
            if (!table.isObject())
            {
                return result;
            }

            for (const auto& contract : table.getMemberNames())
            {
                result[contract] = static_cast<int64_t>(table[contract].asDouble());
            }
            return result;
        }
    } // namespace

        bool risk_config_t::has_conf_positions() const
        {
            return !long_yesterday.empty() || !long_today.empty() || !short_yesterday.empty() || !short_today.empty();
        }

        risk_config_t risk_config_t::parse(const Json::Value& risk, const Json::Value& symbol)
        {
            risk_config_t config;
            config.total_margin = risk["total_margin"].asDouble();
            config.default_max_size = risk["default_max_size"].asInt();
            config.default_max_net_size = risk["default_max_net_size"].asInt();
            config.capital_check_seconds = risk["capital_check_seconds"].asInt();
            config.capital_check_tolerance = risk["capital_check_tolerance"].asDouble();
            config.default_max_orders = risk["default_max_orders"].asInt();
            config.default_max_cancels = risk["default_max_cancels"].asInt();
            config.max_daily_loss = risk["max_daily_loss"].asDouble();

            config.max_size = by_contract<int>(risk, "max_size", symbol);
            config.max_net_size = by_contract<int>(risk, "max_net_size", symbol);
            config.margin_rate = by_contract<double>(risk, "margin", symbol);
            config.close_order = by_contract<int>(risk, "close_order", symbol);
            config.max_orders = by_contract<int>(risk, "max_orders", symbol);
            config.max_cancels = by_contract<int>(risk, "max_cancels", symbol);

            if (symbol.isObject())
            {
                for (const auto& port : symbol.getMemberNames())
                {
                    const Json::Value& entry = symbol[port];
                    if (!entry.isMember("contract"))
                    {
                        continue;
                    }

                    const double max_price = entry["max_price"].asDouble();
                    const double min_price = entry["min_price"].asDouble();
                    if (max_price > 0.0 && min_price > 0.0 && max_price >= min_price)
                    {
                        config.price_limits[entry["contract"].asString()] = { max_price, min_price };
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
            const conf::conf_t::json_t risk(conf::conf_t::get("risk"));
            const conf::conf_t::json_t symbol(conf::conf_t::get("symbol"));
            return parse(risk, symbol);
        }

        risk_config_t risk_config_t::from_file(const std::string& path)
        {
            std::ifstream input(path);
            Json::Value risk;
            Json::Reader reader;
            if (!input.is_open() || !reader.parse(input, risk))
            {
                PLOUTUS_LOGE("{} cannot read risk config file={} error={}", k_log_tag, path,
                    input.is_open() ? reader.getFormattedErrorMessages() : std::string("open failed"));
                return {};
            }

            const conf::conf_t::json_t symbol(conf::conf_t::get("symbol"));
            return parse(risk, symbol);
        }
    } // namespace trade
} // namespace ploutus
