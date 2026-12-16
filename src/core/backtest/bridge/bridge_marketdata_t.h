/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge_marketdata_t — 二进制行情文件回放桥：从 storage 读 tick 推 PUB_MKT，驱动 td_sim 与策略。
 *
 * 内嵌 tick_replay_feed_t 处理 SUB_SYM，按录播顺序向策略分发 tick。
 */
#ifndef __PLOUTUS_BRIDGE_BRIDGE_MARKETDATA_T__
#define __PLOUTUS_BRIDGE_BRIDGE_MARKETDATA_T__

#include "bridge_t.h"

namespace ploutus
{
    namespace bridge
    {
        /*
         * run() 按 tradingday 过滤并顺序回放 inputfile 中的 market_update。
         *
         * 内嵌 tick_replay_feed_t 实现 SUB_SYM 与 tick 推送；add_strategy 加载 pricer regression_t。
         */
        class bridge_marketdata_t : public bridge_t
        {
            public:
                /*
                 * @param inputfile  二进制行情 storage 路径
                 * @param tradingday 仅回放该交易日的 tick（YYYYMMDD）
                 * @param td         共享仿真柜台，与 bridge_t 基类一致
                 */
                bridge_marketdata_t(const std::string& inputfile, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td);
                bridge_marketdata_t(const bridge_marketdata_t&) = delete;
                bridge_marketdata_t& operator = (const bridge_marketdata_t&) = delete;
                ~bridge_marketdata_t() = default;

                /* 打开 inputfile，逐 tick PUB_MKT 至 tick_feed_ 直至 EOF；返回末 tick exchange 时间。 */
                virtual uint64_t run() override final;

                /* 按 strategy_info.conf 名称构造 regression_t 并加入 strats_。 */
                virtual void add_strategy(const std::string& strategy) override final;

            private:
                class tick_replay_feed_t;

            private:
                std::string trading_day_;                        // 仅回放该交易日 tick（YYYYMMDD）
                std::shared_ptr<tick_replay_feed_t> tick_feed_;  // 内嵌的 Ss：处理 SUB_SYM，推送 PUB_MKT
        };
    }
}

#endif
