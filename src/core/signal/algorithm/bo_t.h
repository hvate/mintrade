/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bo_t — 买卖价差因子（Bid-Offer Spread）：买卖价差按 ticksize 归一化后在窗口内 SHIFT/AVG。
 * signals.conf var=bo。详见 README §4.12。
 */
#ifndef __PLOUTUS_SIGNAL_BO_T__
#define __PLOUTUS_SIGNAL_BO_T__

#include "algorithm_i.h"

#include "datum_t.h"
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /* 买卖价差因子：(ask-bid)/ticksize 在窗口内 SHIFT/AVG 聚合。 */
            class bo_t final : public algorithm_i
            {
                public:
                    /*
                     * @param post        mode 后处理
                     * @param keep_extra  SHIFT 时为 1
                     * @param seconds     len 秒
                     * @param ticksize    (ask-bid)/ticksize 归一化
                     */
                    bo_t(post_func_t post, size_t keep_extra, int64_t seconds, double ticksize);

                    /* 有效 md：价差 tick 数写入 datum_。 */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /* 前置 is_ready()；post_(back, front, sum, size)。 */
                    virtual double get_val() override;

                private:
                    post_func_t post_;     // mode 后处理（SHIFT/AVG）
                    datum_t<> datum_;      // (ask-bid)/ticksize 样本窗口
                    double ticksize_;      // 价差 tick 归一化除数
            };
        }
    }
}

#endif
