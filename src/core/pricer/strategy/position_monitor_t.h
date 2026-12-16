/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_monitor_t — 策略侧持仓与盈亏记账：跟踪实际/理论仓位、滑点、手续费。
 *
 * 由 order_handler_t 在 on_order_placed / on_trade_done / on_price_updated 时更新；
 * regression_t 通过 order_handler 读取 current_position、theo_position 做风控与平仓决策。
 * 手续费支持 fixed（按手）与 proportional（按成交额×乘数）两种 commission_mode。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_POSITION_MONITOR_T__
#define __PLOUTUS_PRICER_STRATEGY_POSITION_MONITOR_T__

#include <mutex>
#include <cmath>
#include <cstdint>
#include <string>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /* 线程安全持仓快照：realized/unrealized 与 theo_* 并行，便于对比执行滑点。 */
            class position_monitor_t
            {
                public:
                    struct position_t
                    {
                        double   realized_pnl = 0.0;           // 已实现盈亏（成交累计）
                        double   unrealized_pnl = 0.0;         // 未实现盈亏（mid 标记）
                        double   theo_r_pnl = 0.0;             // 理论已实现（按 target_px）
                        double   theo_u_pnl = 0.0;             // 理论未实现
                        int64_t  current_position = 0;         // 实际持仓（手）；成交后更新
                        int64_t  theo_position = 0;            // 理论持仓；place_order 前预扣
                        double   theo_price = NAN;             // 最近一笔下单价，仅供日志查看；成交的理论价取该笔委托自己的价格
                        double   avg_filled_price = NAN;       // 实际成交均价
                        double   avg_target_price = NAN;       // 理论均价：各笔成交按所属委托价加权，滑点对比基准
                        uint64_t total_volume = 0L;            // 累计成交手数
                        double   total_commission = 0.0;       // 实际手续费累计
                        double   total_theo_commission =0.0;   // 理论手续费累计
                        double   avg_slippage = 0.0;           // 平均滑点（tick）；每笔成交更新

                        // 已实现 + 未实现 − 实际手续费。
                        double get_total_pnl() const
                        {
                            return realized_pnl + unrealized_pnl - total_commission;
                        }

                        // 理论盈亏减理论手续费。
                        double get_total_theo_pnl() const
                        {
                            return theo_r_pnl + theo_u_pnl - total_theo_commission;
                        }
                    };

                /* 一笔成交记的手续费，以及记完之后的累计值。 */
                struct fill_fee_t
                {
                    double commission = 0.0;            // 这笔按成交价算的手续费
                    double theo_commission = 0.0;       // 这笔按目标价算的手续费
                    double total_commission = 0.0;      // 记完这笔后的累计
                    double total_theo_commission = 0.0;
                };

                public:
                    /* 仅合约名；commission 默认 fixed 0。 */
                    explicit position_monitor_t(const std::string& contract);

                    /*
                     * @param commission_mode 收费方式："fixed" 按手数收，其他（如 "proportional"）按成交额收
                     * @param commission_rate 费率或每手费用
                     * @param ticksize        滑点 tick 对齐
                     * @param multiplier      合约乘数，proportional 用
                     */
                    position_monitor_t(const std::string& contract, const std::string& commission_mode, double commission_rate, double ticksize, double multiplier);

                    /* 线程安全拷贝当前 position_。 */
                    position_t get_position() const;

                    /* 把持仓 / 盈亏摘要写进日志。 */
                    void log(const std::string& prefix);

                    /*
                     * 每 tick 更新 unrealized/theo_u_pnl（mid_px 标记市值）。
                     * 副作用：不改变 current_position。
                     */
                    void on_price_updated(double mid_px);

                    /* 拒单：回滚 on_order_placed 的理论持仓增量。 */
                    void on_order_rejected(int64_t volume);

                    /* 仅在策略账本为空且无在途意图时，采纳权威策略持仓作为盈亏基线。 */
                    bool adopt_position(int64_t volume, double filled_price);

                    /*
                     * place_limit_order 前调用：更新 theo_position、theo_price。
                     * @param volume 带符号目标量
                     */
                    void on_order_placed(int64_t volume, double price);

                    /*
                     * 成交/撤单回报：更新 current_position、realized、滑点与 commission。
                     * @param cancel_volume 未成交撤单量
                     * @param order_price 这笔成交所属委托的价格（回报的 target_px），作为理论价；
                     *                    不是正的有限值（市价单、来源不明的成交）时按成交价算，滑点记 0
                     */
                    fill_fee_t on_trade_done(int64_t filled_volume, int64_t cancel_volume, double filled_price, double order_price);

                    /* 手续费算式，日志用：fixed 为 "费率*手数"，按成交额为 "费率*手数*价格*乘数"。 */
                    std::string commission_formula(int64_t volume, double price) const;

                private:
                    void update_avg_slippage();
                    double calc_commission(int64_t volume, double price) const;
                    /* 把一笔成交并入 current_position / 均价 / 已实现盈亏；调用方须持 mutex_。 */
                    void apply_fill_no_lock(int64_t filled_volume, double filled_price, double target_price);
                    /* 盈亏按一个 tick 的价值取整。 */
                    double round_to_tick_value(double pnl) const;
                    position_monitor_t(const std::string& contract, const std::string& symbol);

                private:
                    mutable std::mutex mutex_;
                    position_t position_;              // 持仓 / 盈亏快照（加锁保护）

                    const double ticksize_;            // 滑点 tick 对齐
                    const double multiplier_;          // 合约乘数；proportional 手续费用
                    const std::string contract_;       // 合约名；日志与 commission 上下文
                    const double commission_rate_;     // 费率或每手费用
                    const bool commission_mode_fixed_; // true=fixed 按手；false=proportional 按成交额
            };
        }
    }
}

#endif
