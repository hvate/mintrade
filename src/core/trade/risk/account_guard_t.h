/*
 * 2026 Hvate
 * All rights reserved.
 *
 * account_guard_t.h — Ts 的账户级关卡：规则链按单笔订单检查，这里按整个账户拦截。
 *   - 报单 / 撤单笔数：按合约计本交易日 Ts 发往柜台的笔数（反手拆单每段算一笔），到上限后拒新单。
 *     撤单本身不拦，免得挂单撤不下来；撤单笔数到上限只是不再接新单。
 *   - 当日亏损熔断：每次资金回报算「平仓盈亏 + 持仓盈亏 - 手续费」，亏损达到 max_daily_loss 时停止交易。
 *   - 停止交易：只接受不含开仓量的单（纯平仓），由人工 halt_trading 或亏损熔断触发，resume_trading 恢复。
 * 只在 Ts 工作线程上使用，不加锁。
 */
#ifndef __PLOUTUS_OMS_ACCOUNT_GUARD_T__
#define __PLOUTUS_OMS_ACCOUNT_GUARD_T__

#include "risk_config_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"

#include <map>
#include <string>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ploutus
{
    namespace trade
    {
        class account_guard_t final
        {
            public:
                struct counters_t
                {
                    int64_t orders = 0;
                    int64_t cancels = 0;
                };

                struct status_t
                {
                    bool halted = false;
                    std::string halt_reason;
                    std::optional<double> daily_pnl;      // 最近一次资金回报算出的当日盈亏；柜台不报盈亏时为空
                    std::map<std::string, counters_t> counters;
                };

                account_guard_t() = default;
                explicit account_guard_t(const risk_config_t& config);

                void reload(const risk_config_t& config);
                /* 日志标签带上账户名（"[account_guard:<账户>]"）；在打任何日志之前设置。 */
                void set_log_name(const std::string& name);

                /*
                 * 下单准入。opens：这笔单是否含开仓量；exchange_orders：要发往柜台的笔数（反手拆单为段数）。
                 * 通过返回 NO_ERROR。检查顺序：停止交易 → 报单笔数 → 撤单笔数。
                 */
                ploutus::protobuf::order_result_t::reject_reason_t check(const std::string& contract, bool opens,
                                                                          std::size_t exchange_orders) const;

                void count_order(const std::string& contract);
                void count_cancel(const std::string& contract);
                /* 重启后由订单流水恢复的计数；取较大值，不会把已计的笔数改小。 */
                void restore(const std::map<std::string, counters_t>& counters);
                /*
                 * 柜台换了交易日：笔数换成新交易日流水里的（通常为空），当日盈亏等下一次资金回报重算。
                 * 停止交易状态不动，熔断后要人工 resume_trading。
                 */
                void start_trading_day(const std::map<std::string, counters_t>& counters);
                counters_t counters(const std::string& contract) const;

                /*
                 * 资金回报（查询成功的那份）：更新当日盈亏，本次新触发亏损熔断时返回 true（已在停止状态不算新触发）。
                 * 柜台不报平仓 / 持仓盈亏时不查亏损，配了 max_daily_loss 的话打一次 WARN。
                 */
                bool on_capital(const ploutus::protobuf::query_customercapital_t& capital);
                std::optional<double> daily_pnl() const { return daily_pnl_; }

                /* 停止交易；已在停止状态时不改原因，返回 false。 */
                bool halt(const std::string& reason);
                /* 恢复交易；本来没停返回 false。 */
                bool resume();
                bool halted() const { return halted_; }
                const std::string& halt_reason() const { return halt_reason_; }

                status_t status() const;

            private:
                static int64_t limit_of(const std::map<std::string, int>& by_contract, int fallback,
                                        const std::string& contract);

                std::string tag_ = "[account_guard]";
                risk_config_t config_;
                std::map<std::string, counters_t> counters_;
                std::optional<double> daily_pnl_;
                bool pnl_unsupported_logged_ = false;
                bool halted_ = false;
                std::string halt_reason_;
        };
    } // namespace trade
} // namespace ploutus

#endif
