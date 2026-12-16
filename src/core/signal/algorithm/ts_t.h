/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ts_t — 偏斜因子：价格变化相对盘口偏斜（买卖量不对称）的归一化指标。
 * signals.conf var=ts。详见 README §4.10。
 */
#ifndef __PLOUTUS_SIGNAL_TS_T__
#define __PLOUTUS_SIGNAL_TS_T__

#include "algorithm_i.h"

#include "datum_t.h"
#include <functional>
#include <deque>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /* 偏斜因子：价格变化相对买卖量偏斜的归一化指标，维护 skew_ 状态。 */
            class ts_t final : public algorithm_i
            {
                public:
                    /*
                     * @param field_func  价格字段
                     * @param pwr         skew 相关幂变换
                     * @param post        mode 后处理
                     * @param keep_extra  SHIFT 时为 1
                     * @param seconds     len 秒
                     * @param ticksize    价格变化 tick 归一化
                     */
                    ts_t(field_func_t field_func, pwr_func_t pwr, post_func_t post, size_t keep_extra, int64_t seconds, double ticksize);

                    /*
                     * 维护 skew_（买卖量不对称）与 field 价格差，写入 datum_。
                     * 无效 md 跳过。
                     */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /* 前置 is_ready()；post_ 组合 skew 与价格变化样本。 */
                    virtual double get_val() override;

                private:
                    field_func_t field_func_;  // 价格字段；与上 tick 差分算变化
                    pwr_func_t pwr_;           // skew 相关幂变换
                    post_func_t post_;         // mode 后处理
                    datum_t<> datum_;          // 时间滚动样本窗口
                    double ticksize_;          // 价格变化 tick 归一化
                    double skew_;              // 买卖量不对称状态；每 tick 由盘口更新
            };
        }
    }
}

#endif
