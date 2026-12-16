/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bv_t — 盘口量因子（Book Volume）：买一/卖一挂单量经 calc/pwr 后写入时间窗口，mode 决定 SELF/SHIFT/AVG 输出。
 * signals.conf var=bv；tick 由盘口价差 sqrt((ask-bid)/ticksize) 估计。详见 README §4.1。
 */
#ifndef __PLOUTUS_SIGNAL_BV_T__
#define __PLOUTUS_SIGNAL_BV_T__

#include "datum_t.h"
#include "algorithm_i.h"

#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * 盘口量因子算法：盘口 bid/ask 量经 calc/pwr 写入 datum_t，mode 决定 get_val 后处理。
             *
             * 何时使用：signals.conf var=bv；需有效 bid/ask 价差估计 tick。
             * 生命周期：每 PUB_MKT → process → is_ready → calc_t get_val → PUB_SIG。
             */
            class bv_t final : public algorithm_i
            {
                public:
                    /*
                     * @param calc        algorithm_factory 按 signals.conf calc 注入（如 RATIO）
                     * @param pwr         样本幂变换（如 sqrt）
                     * @param post        mode 对应 _self/_shift/_avg
                     * @param keep_extra  SHIFT 时为 1，否则 0
                     * @param seconds     signals.conf len（秒）
                     * @param ticksize    合约 tick，用于价差归一化
                     */
                    bv_t(calc_func_t calc, pwr_func_t pwr, post_func_t post, size_t keep_extra, int64_t seconds, double ticksize);

                    /*
                     * 盘口有效时：tick=sqrt((ask-bid)/ticksize)，val=pwr(calc(bv,av,tick))，datum_.add()。
                     * 无效 md 跳过，不推进窗口。
                     */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /*
                     * 前置：is_ready() 且 datum_ 非空。
                     * @return post_(back.val, front.val, sum, size)；AVG 时等价 newest - get_mean()。
                     */
                    virtual double get_val() override;

                private:
                    calc_func_t calc_;     // signals.conf calc（如 RATIO）：组合 bv/av/tick
                    pwr_func_t pwr_;       // 样本幂变换（如 sqrt）
                    post_func_t post_;     // mode 后处理：_self/_shift/_avg
                    double ticksize_;      // 合约 tick；价差归一化 sqrt((ask-bid)/ticksize)
                    datum_t<> datum_;      // len 秒滚动窗口；就绪后 get_val 读 back/front/sum
            };
        }
    }
}
#endif
