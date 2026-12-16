/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t 各交易模式（pricer_type）的声明。实现各在 modes/<名字>_mode_t.cpp，
 * 每个文件里是该模式的参数读取（init_*_param）、行情 / 信号入口和下单逻辑。
 * 模式自己的参数是类成员 mode_param_（值初始化，未配置的字段为 0）；signal / bigsig 等共用参数仍在 regression_t::param_。
 *
 *   pricer_type                         类                      mode_param_ 类型
 *   NEXT_TICK_MR / NEXT_TICK_MR_BIG_SIG take_mode_t             take_param_t
 *   SAME_TICK_TAKER                     same_tick_mode_t        take_param_t（继承 take_mode_t）
 *   EARLY_NEXT_TICK_MR                  fast_mode_t             take_param_t（继承 take_mode_t）
 *   SAME_TICK_PATS                      pats_mode_t             take_param_t（继承 take_mode_t）
 *   NEXT_TICK_SWING                     swing_mode_t            swing_param_t
 *   BAR_INTERVAL                        bar_interval_mode_t     bar_interval_param_t
 *   VOLUME_REVERSE                      volume_reverse_mode_t   volume_reverse_param_t
 *   VOLUME_BAR                          volume_bar_mode_t       volume_bar_param_t
 *   NEXT_TICK_TOP                       top_mode_t              top_param_t
 *   DAILY_PLAIN                         daily_mode_t            daily_param_t
 *   BAR_TOP                             bartop_mode_t           bartop_param_t，另有 bar_size_
 *   INTRADAY_VOLUME                     intraday_volume_mode_t  intraday_volume_param_t
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_MODES_PRICER_MODES__
#define __PLOUTUS_PRICER_STRATEGY_MODES_PRICER_MODES__

#include "../pricer_mode_t.h"
#include "ploutus/runtime/actor_t.h"

#include <atomic>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /* NEXT_TICK_MR / NEXT_TICK_MR_BIG_SIG：每 tick 按 tgt_px ± take 吃单（signal + bigsig）。 */
            class take_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { take_md_logic(); }
                    void show_param() override;

                protected:
                    /* take、low_take、late_exec。 */
                    void init_take_param(const std::string& strategy, take_param_t& param);
                    void take_md_logic();
                    /* 根据 prepare_take_order 输出执行撤单与 smart_* 发单。 */
                    void take_trading_logic();
                    /* 计算目标成交量与需撤量。 */
                    void prepare_take_order(int64_t& tgt_vol, int64_t& cancel_vol);
                    /* 按最坏情况收紧下单量：同向在途单（含撤单中、未确认）全成交后再加这笔，持仓不超过 size。 */
                    int64_t cap_by_open_orders(int64_t volume);
                    void print_param(const take_param_t& param);

                    take_param_t mode_param_{};
            };

            /* SAME_TICK_TAKER：同一 tick 内信号更新即触发 take_trading_logic。 */
            class same_tick_mode_t : public take_mode_t
            {
                public:
                    using take_mode_t::take_mode_t;
                    void on_market() override { same_tick_md_logic(); }
                    void on_signal() override { same_tick_signal_logic(); }

                private:
                    void same_tick_md_logic();
                    /* PUB_SIG 先于 PUB_MKT 时的信号触发路径。 */
                    void same_tick_signal_logic();
            };

            /*
             * EARLY_NEXT_TICK_MR（FAST）：PUB_MKT 后在本模式的执行器上登记 late_exec 后到期的定时任务，到期 IOC / 市价发单。
             * 执行器是本对象自己的 actor_t 工作线程，不拿策略锁：只读 fast_tradable_，经 snapshot_mutex_ 取信号、bigsig、盘口快照。
             * 执行器在 shutdown / 析构时 join（executor_ 最后声明、最先析构），任务里用到的本对象和 regression_t 成员都还在。
             */
            class fast_mode_t : public take_mode_t
            {
                public:
                    using take_mode_t::take_mode_t;
                    void on_market() override { fast_md_logic(); }
                    /* PUB_MKT / PUB_SIG 处理完：刷新 FAST 线程用的快照。 */
                    void after_update() override { refresh_fast_snapshot(); }
                    /* 离开 TRADING（可能来自控制线程）：只关闸，不碰行情快照。 */
                    void on_status_changed(regression_stat_t::trading_status_t status) override;
                    /* take 参数 + 启动执行器。 */
                    void init(const std::string& strategy_name) override;
                    /* 关闸，作废还没到期的延迟单，等正在执行的结束后 join 执行器。 */
                    void shutdown() override;

                private:
                    /* 盘口一档快照（行情缓冲区各字段单独原子，整体读会撕裂）。 */
                    struct fast_quote_t
                    {
                        double bid_px = 0.0;
                        double ask_px = 0.0;
                        int64_t bid_vol = 0;
                        int64_t ask_vol = 0;
                    };

                    void fast_md_logic();
                    void refresh_fast_snapshot();
                    /*
                     * FAST 延迟单（执行器线程，late_exec 到期后）：先看 fast_tradable_，再经 snapshot_mutex_ 取快照下单；
                     * 结束时清除 fast_in_flight_。
                     */
                    static void fast_trading_logic(fast_mode_t* mode, std::string tag,
                        regression_stat_t stat, symbol_info_t symbol, take_param_t param, uint64_t md_time);

                    fast_quote_t fast_quote_;                     // 末次 PUB_MKT 时的买卖一档；snapshot_mutex_ 保护
                    std::atomic<bool> fast_in_flight_{false};     // 延迟单已登记、尚未发完；期间不再登记新的
                    std::atomic<bool> fast_tradable_{false};      // TRADING + 交易时段 + 行情正常
                    runtime::actor_t executor_{ "[fast_mode]" };  // 延迟单执行器；须最后声明（最先析构并 join）
            };

            /* SAME_TICK_PATS：GFD 双边挂单 + 动态撤单维护报价带（读 take 参数）。 */
            class pats_mode_t : public take_mode_t
            {
                public:
                    using take_mode_t::take_mode_t;
                    void on_market() override { pats_md_logic(); }
                    void on_result(int64_t filled_volume, double filled_price) override;

                private:
                    void pats_md_logic();
                    void pats_trading_logic();
            };

            /* NEXT_TICK_SWING：波段持仓 + trailing 止损 + bigsig 入场。 */
            class swing_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { swing_md_logic(); }
                    void show_param() override;

                private:
                    /* take、stop_loss、take_profit。 */
                    void init_swing_param(const std::string& strategy, swing_param_t& param);
                    void swing_md_logic();
                    void swing_trading_logic();
                    void print_param(const swing_param_t& param);

                    swing_param_t mode_param_{};
            };

            /* BAR_INTERVAL：定时 checkpoint 上 top 信号 + 价格相对 market_px 决策（losswin bracket）。 */
            class bar_interval_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { bar_interval_md_logic(); }
                    bool close_on_stop() const override { return false; }
                    void show_param() override;

                private:
                    /* checkpoints、standardized、adjust 等。 */
                    void init_bar_interval_param(const std::string& strategy, bar_interval_param_t& param);
                    void bar_interval_md_logic();
                    /* 到达 bar 边界时记一条盈亏日志。 */
                    void bar_interval_log_pnl();
                    void bar_interval_checkpoint_logic();
                    void print_param(const bar_interval_param_t& param);

                    bar_interval_param_t mode_param_{};
            };

            /* VOLUME_REVERSE：checkpoint 上量突变 + mean/px/std 信号开平（losswin bracket）。 */
            class volume_reverse_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { volume_reverse_md_logic(); }
                    double pos_signal() const override { return mode_param_.pos_signal; }
                    double neg_signal() const override { return mode_param_.neg_signal; }
                    void show_param() override;

                private:
                    /* base_volume_time、checkpoints、volume_thresh 等。 */
                    void init_volume_reverse_param(const std::string& strategy, volume_reverse_param_t& param);
                    void volume_reverse_log_pnl();
                    void volume_reverse_md_logic();
                    void volume_reverse_checkpoint_logic();
                    void print_param(const volume_reverse_param_t& param);

                    volume_reverse_param_t mode_param_{};
            };

            /* VOLUME_BAR：成交量达阈值触发 checkpoint 交易（losswin bracket）。 */
            class volume_bar_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { volume_bar_md_logic(); }
                    double pos_signal() const override { return mode_param_.pos_signal; }
                    double neg_signal() const override { return mode_param_.neg_signal; }
                    void show_param() override;

                private:
                    /* mean_take/px_take、volume_thresh、max_trades 等。 */
                    void init_volume_bar_param(const std::string& strategy, volume_bar_param_t& param);
                    void volume_bar_log_pnl();
                    void volume_bar_md_logic();
                    void volume_bar_checkpoint_logic();
                    void print_param(const volume_bar_param_t& param);

                    volume_bar_param_t mode_param_{};
            };

            /* NEXT_TICK_TOP：采样窗口内累积信号，sample_etime 后一次性开仓（losswin bracket）。 */
            class top_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { top_md_logic(); }
                    bool close_on_stop() const override { return false; }
                    double pos_signal() const override { return mode_param_.pos_signal; }
                    double neg_signal() const override { return mode_param_.neg_signal; }
                    void show_param() override;

                private:
                    /* sample 窗口、flat_time、trade_logic、check_points_flatten 等。 */
                    void init_top_param(const std::string& strategy, top_param_t& param);
                    void top_md_logic();
                    void top_std_logic();
                    void top_sum_logic();
                    void top_open_logic();
                    void print_param(const top_param_t& param);

                    top_param_t mode_param_{};
            };

            /* DAILY_PLAIN：日频 score 驱动调仓（不用信号）。 */
            class daily_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { daily_plain_md_logic(); }
                    /* 记成交价与持仓，作为下一次调仓的入场 / 出场价。 */
                    void on_result(int64_t filled_volume, double filled_price) override;
                    void show_param() override;

                private:
                    /* ma5、volume、capital、fund_bias、exec_time 等。 */
                    void init_daily_param(const std::string& strategy, daily_param_t& param);
                    void daily_plain_md_logic();
                    void daily_plain_calc_score();
                    void daily_plain_trading_logic();
                    void print_param(const daily_param_t& param);

                    daily_param_t mode_param_{};
            };

            /* BAR_TOP：时间 bar 收束后 top 信号 + hl_ratio 开仓。 */
            class bartop_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { bartop_md_logic(); }
                    void show_param() override;

                private:
                    /* take、hl_ratio、stop_loss、take_profit、top_size。 */
                    void init_bartop_param(const std::string& strategy, bartop_param_t& param);
                    void bartop_md_logic();
                    /* bar 内 tick 间检查 take_profit / stop_loss。 */
                    void bartop_check_limit();
                    void bartop_trading_logic();
                    void print_param(const bartop_param_t& param, uint64_t barsize);

                    bartop_param_t mode_param_{};
                    uint64_t bar_size_ = 0;  // 时间 bar 长度（秒），策略级配置 bar_size
            };

            /* INTRADAY_VOLUME：多 stage checkpoint 量价 + 持仓量触发 bracket（不用信号）。 */
            class intraday_volume_mode_t : public pricer_mode_t
            {
                public:
                    using pricer_mode_t::pricer_mode_t;
                    void init(const std::string& strategy_name) override;
                    void on_market() override { intraday_volume_md_logic(); }
                    void show_param() override;

                private:
                    /* volume_thresholds、checkpoints、stops_sizes 等。 */
                    void init_intraday_volume_param(const std::string& strategy, intraday_volume_param_t& param);
                    void intraday_volume_md_logic();
                    void print_param(const intraday_volume_param_t& param);

                    intraday_volume_param_t mode_param_{};
            };
        }
    }
}

#endif
