/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge_t — 回测/仿真编排基类：串联 td_sim、MdReplayer、Ss、Ts 与多策略 regression_t。
 *
 * 子类（如 backtest_bridge_t）实现 add_strategy / run；
 * run 驱动 Md 回放直至结束，汇总 get_total_pnl 等统计。
 * 每个策略的 Ts 由本类建并持有，shutdown()（析构时也调）在调用方线程关停它们。
 * 详见 docs/BACKTEST.md。
 */
#ifndef __PLOUTUS_BRIDGE_BRIDGE_T__
#define __PLOUTUS_BRIDGE_BRIDGE_T__

#include "pricer/strategy/regression_t.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/backtest/exchange/td_sim_i.h"

#include <string>
#include <memory>
#include <vector>
            
namespace ploutus
{
    namespace trade
    {
        class trade_server_t;
    }

    namespace bridge
    {
        /* 回测桥接抽象：持有 td_sim 与 regression_t 列表，run 返回最后行情时间戳。 */
        class bridge_t : public i::lifecycle_i
        {
            public:
                using strat_t = ploutus::pricer::strategy::regression_t;

                /*
                 * @param td 仿真柜台，与所有策略共享。
                 */
                bridge_t(std::shared_ptr<ploutus::exchange::td_sim_i> td);
                bridge_t(const bridge_t&) = delete;
                bridge_t& operator = (const bridge_t&) = delete;
                /* 调 shutdown（异常只记日志） */
                virtual ~bridge_t();

                /* 关停各策略，再关停它们的 Ts（执行完已入队的命令后 join）。幂等；不得在 Ts 工作线程上调用。 */
                void shutdown() override;
            
                /* 按 strategy_info.conf 名称加载并注册 regression_t。 */
                virtual void add_strategy(const std::string& strategy) = 0;

                /* 驱动回放主循环；返回末 tick exchange 时间。 */
                virtual uint64_t run() = 0;

                /* 各策略 get_pnl() 之和。 */
                double get_total_pnl();
                /* 所有 strats_ 中 get_lastupdate() 的最大值（末 tick 交易所时间）。 */
                uint64_t get_lastupdate();
                /* 委托 td_sim 全合约拒单计数。 */
                int get_rejected_order();
                /* 委托 td_sim 全合约完全成交单数。 */
                int get_filled_order();
                /* 委托 td_sim 全合约撤单量。 */
                int get_cancel_qty();
                /* 委托 td_sim 全合约成交量。 */
                int get_filled_qty();

            protected:
                /* 新建一个归本桥持有的 Ts，shutdown 时关停。 */
                std::shared_ptr<trade::trade_server_t> new_trade_server();

                std::vector<std::shared_ptr<strat_t>> strats_;                        // add_strategy 注册的 regression_t 列表
                std::shared_ptr<ploutus::exchange::td_sim_i> td_;                     // 共享仿真柜台；所有策略共用撮合
                std::vector<std::shared_ptr<trade::trade_server_t>> trade_servers_;   // new_trade_server 建的 Ts
        };
    }
}

#endif
