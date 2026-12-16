/*
 * 2026 Hvate
 * All rights reserved.
 *
 * risk_config_t.h — 一个账户的风控配置（risk.conf 解析结果），按值传给 Ts 和账本。
 * 账本、规则链只认这个对象，不读全局配置；同一进程里的多个 Ts 可以各用一份。
 */
#ifndef __PLOUTUS_OMS_RISK_CONFIG_T__
#define __PLOUTUS_OMS_RISK_CONFIG_T__

#include <map>
#include <string>
#include <cstdint>
#include <functional>

// 只在接口里用到引用，前置声明即可，不让每个包含本头的文件都展开 simdjson.h
namespace simdjson
{
    namespace dom
    {
        class element;
    }
}

namespace ploutus
{
    namespace trade
    {
        struct risk_config_t
        {
            struct price_limit_t
            {
                double max_price = 0.0;
                double min_price = 0.0;
            };

            // 账户总保证金预算；> 0 时以它为准，= 0 时用柜台资金快照的可用资金
            double total_margin = 0.0;
            int default_max_size = 0;
            int default_max_net_size = 0;
            // 盘中定时查资金对账：间隔（秒，0 不查）和相对容差（≤ 0 用账本默认值）
            int capital_check_seconds = 0;
            double capital_check_tolerance = 0.0;
            // 盘中定时查持仓、与账本对账的间隔（秒，0 不查）
            int position_check_seconds = 0;
            // 账户级关卡（account_guard_t）：按合约本交易日报单 / 撤单笔数上限（0 不限），当日亏损熔断额（0 不查）
            int default_max_orders = 0;
            int default_max_cancels = 0;
            double max_daily_loss = 0.0;

            // 以下 map 的键都是合约（risk.conf 里写品种 port，解析时按 symbol 配置换成合约）
            std::map<std::string, int> max_size;
            std::map<std::string, int> max_net_size;
            std::map<std::string, double> margin_rate;
            std::map<std::string, int> close_order;
            std::map<std::string, int> max_orders;
            std::map<std::string, int> max_cancels;
            // 涨跌停价，来自 symbol 配置的 max_price / min_price
            std::map<std::string, price_limit_t> price_limits;

            // 启动灌入的持仓（键直接是合约）；多头 ≥ 0、空头 ≤ 0
            std::map<std::string, int64_t> long_yesterday;
            std::map<std::string, int64_t> long_today;
            std::map<std::string, int64_t> short_yesterday;
            std::map<std::string, int64_t> short_today;

            bool has_conf_positions() const;

            /* 由 risk.conf 和 symbol 配置的 JSON 解析；缺的项取默认值。 */
            static risk_config_t parse(const simdjson::dom::element& risk, const simdjson::dom::element& symbol);
            /* 全局配置里的 "risk" 和 "symbol"（单账户进程的默认来源）。 */
            static risk_config_t from_conf();
            /* 读一份 risk.conf 文件，symbol 用全局配置；打不开或解析失败时返回空配置并打 ERROR。 */
            static risk_config_t from_file(const std::string& path);
        };

        // Ts 重载配置时调用，返回最新的风控配置
        using risk_config_source_t = std::function<risk_config_t()>;
    } // namespace trade
} // namespace ploutus

#endif
