/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_fast_t — 快速单策略回测：从 update 文件回放 MKT+SIG，驱动 pricer::regression_t + td_sim。
 *
 * 相比 bridge_marketdata_t 专注单策略、预置 market_update_replay_t 与统计接口（pnl、slippage、拒单数等）。
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSION_FAST_T__
#define __PLOUTUS_BRIDGE_REGRESSION_FAST_T__

#include "pricer/strategy/regression_t.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/backtest/exchange/td_sim_i.h"

#include <memory>
#include <string>

namespace ploutus
{
    namespace trade
    {
        class trade_server_t;
    }

    namespace bridge
    {
        /*
         * 快速单策略回测：从 update 文件回放 MKT+SIG，内嵌 market_update_replay_t 驱动 regression_t。
         *
         * 示例：run("my_take") → 读 update_file → 末 tick 时间 + check_stat 汇总。
         */
        class regression_fast_t : public i::lifecycle_i
        {
            public:
                /*
                 * @param update_file  预合并 MKT+SIG 更新文件
                 * @param tradingday   交易日过滤
                 * @param td           仿真柜台
                 */
                regression_fast_t(const std::string& update_file, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td);
                regression_fast_t(const regression_fast_t&) = delete;
                regression_fast_t& operator = (const regression_fast_t&) = delete;
                /* 调 shutdown（异常只记日志） */
                ~regression_fast_t();

                /* 关停当前策略及其 Ts（执行完已入队的命令后 join）。幂等；之后 run 会建新的一对。 */
                void shutdown() override;

                /*
                 * 加载 strategy_name，回放 update 文件直至结束或 force_break。
                 * @return 末 tick exchange 时间
                 */
                uint64_t run(const std::string& strategy_name, bool force_break = false);

                /* 打印/校验回测统计到日志。 */
                void check_stat();
                /* strategy_ 策略 PnL。 */
                double get_total_pnl();
                /* strategy_ 末 tick exchange 时间。 */
                uint64_t get_lastupdate();
                /* simulated_td_ 拒单计数。 */
                int get_rejected_order();
                int get_filled_order();
                int get_cancel_qty();
                int get_filled_qty();
                /* strategy_ 累计滑点。 */
                double get_slippage();
                double get_pos_signal();
                double get_neg_signal();

            private:
                /* 新 run 前重置 simulated_td_ 统计与 strategy_ 状态。 */
                void reset();
                class market_update_replay_t;
                using strategy_t = ploutus::pricer::strategy::regression_t;

            private:
                std::string trading_day_;                                   // update 文件交易日过滤
                std::shared_ptr<market_update_replay_t> replay_feed_;       // 内嵌 Ss；回放 MKT+SIG 至 strategy_
                std::shared_ptr<strategy_t> strategy_;                      // 单策略 regression_t
                std::shared_ptr<trade::trade_server_t> trade_server_;       // strategy_ 用的 Ts；换策略前先关停
                std::shared_ptr<ploutus::exchange::td_sim_i> simulated_td_; // 共享仿真柜台
        };
    }
}

#endif
