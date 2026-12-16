/*
 * 2026 Hvate
 * All rights reserved.
 *
 * do_t — 持仓量变化因子（Delta Open Interest）：持仓量短窗与长窗变化的比较。
 * signals.conf var=do。详见 README §4.9。
 */
#ifndef __PLOUTUS_SIGNAL_DO_T__
#define __PLOUTUS_SIGNAL_DO_T__

#include "algorithm_i.h"
#include "datum_t.h"
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /* 持仓量变化因子：短长窗 OI 差分经 pwr；长窗 3×短窗 len。 */
            class do_t final : public algorithm_i
            {
                public:
                    /*
                     * @param pwr      短长窗 OI 差分后的幂变换
                     * @param seconds  短窗 len；长窗 datum2_ 为 3×seconds，均 keep_extra=1
                     */
                    do_t(pwr_func_t pwr, int64_t seconds);

                    /*
                     * 有效 md：openinterest 同时写入 datum1_（短）与 datum2_（长）。
                     * is_ready 以 datum2_ 为准（长窗最后就绪）。
                     */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 长窗 datum2_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum2_.is_ready();
                    }

                    /*
                     * pwr_((短窗首尾 OI 差) - (长窗首尾 OI 差)/3)。
                     * 任一阵列空则 NAN。
                     */
                    virtual double get_val() override;

                private:
                    pwr_func_t pwr_;    // 短长窗 OI 差分后的幂变换
                    datum_t<> datum1_;  // 短窗 OI；keep_extra=1
                    datum_t<> datum2_;  // 长窗 3×len OI；is_ready 门槛
            };
        }
    }
}

#endif
