/*
 * 2026 Hvate
 * All rights reserved.
 *
 * tv_t — 成交量因子（Trade Volume）：按成交方向或价差累积成交量权重，输出 sqrt(v1/v2) 类指标。
 * signals.conf var=tv，calc=TYPE|PXDIFF。详见 README §4.2。
 */
#ifndef __PLOUTUS_SIGNAL_TV_T__
#define __PLOUTUS_SIGNAL_TV_T__

#include "datum_t.h"
#include "algorithm_i.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * 成交量因子：按 TYPE/PXDIFF 权重累积买卖侧成交量，输出 tv_pwr 组合指标。
             * datum_ 使用 zero_valfunc，get_val 用 cum_val 首尾差而非 sum_。
             */
            class tv_t final : public algorithm_i
            {
                public:
                    /*
                     * @param weight_func  TYPE 或 PXDIFF 权重（买卖侧 val1/val2）
                     * @param tv_pwr       最终 tv_pwr(v1,v2,ticksize)，如 sqrt 比
                     * @param seconds      len 秒
                     * @param multiplier   成交量缩放
                     * @param ticksize     合约 tick
                     */
                    tv_t(weight_func_t weight_func, tv_pwr_func_t tv_pwr, uint64_t seconds, double multiplier, double ticksize);

                    /*
                     * 有效 md：按 turnover/volume 增量与 weight_func 累积 cum_val1/2，datum_.add(data_t)。
                     * datum_ 使用 zero_valfunc，get_val 不依赖 sum_。
                     */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /*
                     * 前置 is_ready()；用 cum_val 首尾差 + front 锚点还原窗口内 v1/v2，
                     * @return tv_pwr_(v1, v2, ticksize_)。
                     */
                    virtual double get_val() override;

                private:
                    struct data_t
                    {
                        uint64_t time;       // exchange 纳秒时间戳
                        double val1;         // 本 tick 买侧加权量
                        double val2;         // 本 tick 卖侧加权量
                        double mid_px;       // 当 tick mid 价；PXDIFF 权重用
                        double cum_val1;     // 累计买侧权重和（首尾差分得窗口内 v1）
                        double cum_val2;     // 累计卖侧权重和
                        double turnover;     // 当 tick 累计成交额快照
                        double volume;       // 当 tick 累计成交量快照
                    };
                    weight_func_t weight_func_;  // TYPE 或 PXDIFF 买卖侧权重
                    tv_pwr_func_t tv_pwr_;       // 最终 sqrt(v1/v2) 类组合函数
                    double multiplier_;          // 成交量缩放（signals.conf）
                    double ticksize_;            // tv_pwr 第三参数；合约 tick
                    datum_t<data_t> datum_;      // zero_valfunc；仅计数与 cum_val 首尾差
            };
        }
    }
}

#endif
