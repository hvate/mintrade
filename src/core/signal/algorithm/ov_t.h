/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ov_t — Open Interest vs Volume 因子：持仓量变化相对成交量变化。
 * signals.conf var=ov。详见 README §4.8。
 */
#ifndef __PLOUTUS_SIGNAL_OV_T__
#define __PLOUTUS_SIGNAL_OV_T__

#include "algorithm_i.h"
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /** Open Interest vs Volume：短窗 OI 差 / 长窗 volume 差。 */
            class ov_t final : public algorithm_i
            {
                public:
                    /**
                     * @param seconds 短窗 len；长窗 3×seconds。
                    */
                    explicit ov_t(int64_t seconds);

                    /** 有效 md：openinterest 与 volume 分别写入 datum1_/datum2_。 */
                    virtual void process(const protobuf::market_data_t &md) override;

                    /** 长窗 datum2_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum2_.is_ready();
                    }

                    /**
                     * (短窗 OI 差) / (长窗 volume 差)；分母为 0 时 NAN。
                    */
                    virtual double get_val() override;

                private:
                    datum_t<> datum1_;  // 短窗 openinterest 样本
                    datum_t<> datum2_;  // 长窗 volume 样本；is_ready 门槛
            };
        }
    }
}

#endif
