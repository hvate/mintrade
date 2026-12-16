/*
 * 2026 Hvate
 * All rights reserved.
 *
 * margin_book_t — 账户保证金（Margin Manager）：保证金预算、按合约的保证金率、合约 / 账户保证金占用的计算，
 * 启动资金快照（预算取柜台可用 + 已占用）和盘中资金对账。
 * 不带锁：只由 order_ledger_t 持账本锁调用。
 */
#ifndef __PLOUTUS_OMS_MARGIN_BOOK_T__
#define __PLOUTUS_OMS_MARGIN_BOOK_T__

#include "order_types_t.h"
#include "ploutus/trade/risk/risk_config_t.h"
#include "protobuf/query_t.pb.h"

#include <map>
#include <cmath>
#include <string>
#include <cstdint>

namespace ploutus
{
    namespace trade
    {
        class margin_book_t final
        {
            public:
                /* 一次盘中资金对账的结果（Ts 据此报告警）。 */
                struct capital_check_t
                {
                    bool checked = false;               // 应答里有资金行，做了对账
                    double ledger_margin = NAN;         // 账本占用保证金（持仓 + 在途预占）
                    double ctp_margin = NAN;            // 柜台 CurrMargin + FrozenMargin；柜台不给时为 NaN
                    double margin_tolerance = 0.0;      // 保证金差额容差
                    int margin_mismatch_checks = 0;     // 保证金连续超差次数
                    double ledger_headroom = NAN;       // 本地余量：预算 − 账本占用
                    double available = NAN;             // 柜台可用资金
                    int headroom_shortfall_checks = 0;  // 本地余量连续超过柜台可用的次数
                };

                /*
                 * 换成新配置：total_margin > 0 时预算取配置（否则等资金快照），保证金率整表替换，资金对账间隔和容差。
                 * 打预算来源、各合约保证金率和对账配置。
                 */
                void reload(const risk_config_t& config);

                /* 预算加 diff（运维调整）。 */
                void adjust_budget(long diff);

                double budget() const { return budget_; }
                bool budget_from_conf() const { return budget_from_conf_; }
                int capital_check_seconds() const { return capital_check_seconds_; }

                /* 合约保证金率；risk.conf 没配时为 -1（开仓会被拒 EXCEED_MARGIN）。 */
                double rate(const std::string& contract) const;

                /* 一个合约的保证金占用（持仓 + 在途开仓预占，多空取大，见 contract_margin_cost）。 */
                double contract_cost(const std::string& contract, const position_snapshot_t& position) const;

                /* 各合约 margin_cost 之和。 */
                static double total(const std::map<std::string, position_snapshot_t>& positions);

                /* 开仓成交 volume 手（带符号）按委托价 price 的保证金；保证金率或乘数不可用时 valued 为 false、返回 0。 */
                double fill_margin(const std::string& contract, int64_t volume, double price, bool& valued) const;

                /* 启动资金快照：预算不来自配置时取 柜台可用 + occupied（账本已占用）；配置的预算比这个大时 WARN。 */
                void apply_capital_snapshot(const protobuf::query_customercapital_t& capital, double occupied);

                /*
                 * 盘中定时资金查询的应答：与柜台对账，只打日志，不改预算。
                 * 比两项：账本占用保证金 vs 柜台 CurrMargin + FrozenMargin；本地余量（预算 − 账本占用）vs 柜台可用资金。
                 * 超出容差连续两次才打 WARN，避开成交回报与查询时点错开造成的一次性差额。
                 */
                capital_check_t check_capital(const protobuf::query_customercapital_t& capital, double ledger_margin);

                /* 日志标签（账本的标签，带账户名）；在打任何日志之前设置。 */
                void set_log_tag(const std::string& tag) { tag_ = tag; }

            private:
                std::string tag_ = "[order_ledger]";
                double budget_ = 0.0;                       // 本系统可用的总保证金预算（不是柜台 Available）
                bool budget_from_conf_ = false;             // 预算来自 risk.conf total_margin
                std::map<std::string, double> rates_;       // 合约 → 保证金率
                int capital_check_seconds_ = 0;             // 盘中查资金间隔（秒），0 不查
                double capital_check_tolerance_ = 0.0;      // 资金对账相对容差
                double last_ctp_commission_ = NAN;          // 上次柜台手续费（算增量打日志）
                int margin_mismatch_streak_ = 0;            // 保证金连续超差次数
                int headroom_shortfall_streak_ = 0;         // 本地余量连续超过柜台可用的次数
        };
    } // namespace trade
} // namespace ploutus

#endif
