/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regressionv3_t — 单策略回测宿主：外接 Ss 的 sender 加 td_sim，不内嵌模拟的 Ss。
 *
 * 用于与真实的 Ss 或共享的 Ss 实例联调回测；统计接口与 regression_fast_t 类似。
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSIONV3_T__
#define __PLOUTUS_BRIDGE_REGRESSIONV3_T__

#include "ploutus/interface/sender_i.h"
#include "pricer/strategy/regression_t.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/backtest/exchange/td_sim_i.h"

#include <memory>
#include <string>
#include <vector>

namespace ploutus
{
    namespace trade
    {
        class trade_server_t;
    }

    namespace bridge
    {
        /*
         * 单策略回测宿主：外接 Ss 的 sender，不内嵌模拟的 Ss。
         * 构造时加载 strategy 并 register 至 td_ / ss_。
         */
        class regressionv3_t : public i::lifecycle_i
        {
            public:
                /*
                 * @param strategy_name  strategy_info.conf 策略名
                 * @param tradingday     交易日
                 * @param td             仿真柜台
                 * @param ss             外部 Ss 的 sender
                 */
                regressionv3_t(const std::string& strategy_name, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td, std::shared_ptr<ploutus::i::sender_i> ss);
                regressionv3_t(const regressionv3_t&) = delete;
                regressionv3_t& operator = (const regressionv3_t&) = delete;
                /* 调 shutdown（异常只记日志） */
                ~regressionv3_t();

                /* 关停策略，再关停它的 Ts（执行完已入队的命令后 join）。幂等。 */
                void shutdown() override;

                int get_cancel_qty();
                int get_filled_qty();
                int get_filled_order();

                /* core_ 累计滑点。 */
                double get_slippage();

                /* core_ 策略 PnL。 */
                double get_total_pnl();
                int get_rejected_order();
                uint64_t get_lastupdate();

            private:
                using core_t = pricer::strategy::regression_t;

            private:
                std::shared_ptr<trade::trade_server_t> trade_server_; // core_ 用的 Ts；须先于 core_ 声明（构造顺序）
                std::shared_ptr<core_t> core_;                        // 加载的 regression_t 策略实例
                std::shared_ptr<ploutus::exchange::td_sim_i> td_;     // 外接仿真柜台；与外部 Ss 联调
        };
    }
}

#endif
