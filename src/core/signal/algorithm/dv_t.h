/*
 * 2026 Hvate
 * All rights reserved.
 *
 * dv_t — 成交量变化因子（Delta Volume）：短窗与长窗成交量变化率之比（固定 keep_extra=1）。
 * signals.conf var=dv。详见 README §4.7。
 */
#ifndef __PLOUTUS_SIGNAL_DV_T__
#define __PLOUTUS_SIGNAL_DV_T__

#include "algorithm_i.h"
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * 成交量变化因子：短窗 volume 增量 / 长窗（3×len）volume 增量。
             * is_ready 以长窗 datum2_ 为准；分母为 0 返回 NAN。
             */
            class dv_t final : public algorithm_i
            {
                public:
                    /*
                     * @param seconds 短窗 len；datum2_ 为 3×seconds 长窗。
                     */
                    explicit dv_t(int64_t seconds);

                    /* 有效 md：累计 volume 写入双窗口。 */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 长窗 datum2_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum2_.is_ready();
                    }

                    /* 短窗 volume 增量 / 长窗 volume 增量；长窗增量为 0 时返回 NAN。 */
                    virtual double get_val() override;

                private:
                    datum_t<> datum1_;  // 短窗 len 秒；累计 volume 样本
                    datum_t<> datum2_;  // 长窗 3×len 秒；is_ready 以本窗为准
            };
        }
    }
}

#endif
