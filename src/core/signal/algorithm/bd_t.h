/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bd_t — 盘口深度因子（Bid Depth）：买一量与卖一量比值经 pwr 后在窗口内聚合。
 * signals.conf var=bd。详见 README §4.11。
 */
#ifndef __PLOUTUS_SIGNAL_BD_T__
#define __PLOUTUS_SIGNAL_BD_T__

#include "algorithm_i.h"

#include "datum_t.h"
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /* 盘口深度因子：bid/ask 量比经 pwr 后窗口聚合；keep_extra 固定 1。 */
            class bd_t final : public algorithm_i
            {
                public:
                    /*
                     * @param pwr      比值幂变换
                     * @param post     mode 后处理；bd 固定 keep_extra=1
                     * @param seconds  len 秒
                     */
                    bd_t(pwr_func_t pwr, post_func_t post, int64_t seconds);

                    /* 有效 md：bid/ask 量比经 pwr 后 datum_.add()；无效跳过。 */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /* 前置 is_ready()；post_ 组合窗口样本。 */
                    virtual double get_val() override;

                private:
                    pwr_func_t pwr_;   // bid/ask 量比幂变换
                    post_func_t post_; // mode 后处理；keep_extra 固定 1
                    datum_t<> datum_;  // 量比样本窗口
            };
        }
    }
}

#endif
