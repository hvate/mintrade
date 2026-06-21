/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_fast_t — 快速单策略回测：从 update 文件回放 MKT+SIG，驱动 pricer::regression_t + td_sim。
 *
 * 相比 bridge_marketdata_t 专注单策略、预置 ss_t 与统计接口（pnl、slippage、拒单数等）。
 */

#ifndef __PLOUTUS_BRIDGE_REGRESSION_FAST_T__
#define __PLOUTUS_BRIDGE_REGRESSION_FAST_T__

#include "ploutus/exchange/td_sim_i.h"
#include "pricer/strategy/regression_t.h"

#include <memory>
#include <string>

namespace ploutus
{
    namespace bridge
    {
        /**
        * 快速单策略回测：从 update 文件回放 MKT+SIG，内嵌 ss_t 驱动 regression_t。
        *
        * 示例：run("my_take") → 读 update_file → 末 tick 时间 + check_stat 汇总。
        */
        class regression_fast_t
        {
            public:
                /**
                 * @param update_file  预合并 MKT+SIG 更新文件
                 * @param tradingday   交易日过滤
                 * @param td           仿真柜台
                */
                regression_fast_t(const std::string& update_file, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td);
                regression_fast_t(const regression_fast_t&) = delete;
                regression_fast_t& operator = (const regression_fast_t&) = delete;
                ~regression_fast_t() = default;

                /**
                 * 加载 strategy_name，回放 update 文件直至结束或 force_break。
                 * @return 末 tick exchange 时间
                */
                uint64_t run(const std::string& strategy_name, bool force_break = false);

                /** 打印/校验回测统计到日志。 */
                void check_stat();
                /** core_ 策略 PnL。 */
                double get_total_pnl();
                /** core_ 末 tick exchange 时间。 */
                uint64_t get_lastupdate();
                /** td_ 拒单计数。 */
                int get_rejected_order();
                int get_filled_order();
                int get_cancel_qty();
                int get_filled_qty();
                /** core_ 累计滑点。 */
                double get_slippage();
                double get_pos_signal();
                double get_neg_signal();

            private:
                /** 新 run 前重置 td_ 统计与 core_ 状态。 */
                void reset();
                class ss_t;
                using core_t = ploutus::pricer::strategy::regression_t;

            private:
                std::string tradingday_;                              // update 文件交易日过滤
                std::shared_ptr<ss_t> ss_;                            // 内嵌 Ss；回放 MKT+SIG 至 core_
                std::shared_ptr<core_t> core_;                        // 单策略 regression_t
                std::shared_ptr<ploutus::exchange::td_sim_i> td_;     // 共享仿真柜台
        };
    }
}

#endif
