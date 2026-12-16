/*
 * 2026 Hvate
 * All rights reserved.
 *
 * wd_t — 加权偏离因子（Weighted Deviation）：价格相对盘口量加权均价的偏离。
 * signals.conf var=wd。详见 README §4.6。
 */
#ifndef __PLOUTUS_SIGNAL_WD_T__
#define __PLOUTUS_SIGNAL_WD_T__

#include "datum_t.h"
#include "algorithm_i.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /* 加权偏离因子：价格相对量加权 mid 的偏离，经 post（SELF/SHIFT/AVG）输出。 */
            class wd_t : public algorithm_i
            {
                public:
                    /*
                     * @param field_func  价格字段（LAST/MID 等）
                     * @param post        mode 后处理（SELF/SHIFT/AVG）
                     * @param keep_extra  SHIFT 时为 1
                     * @param seconds     len 秒
                     */
                    wd_t(field_func_t field_func, post_func_t post, size_t keep_extra, uint64_t seconds);

                    /* 有效 md：价格相对量加权 mid 的偏离经 post 写入 datum_。 */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /* 前置 is_ready()；post_ 组合 back/front/sum/size。 */
                    virtual double get_val() override;

                private:
                    field_func_t field_func_;  // 价格字段提取（LAST/MID 等）
                    post_func_t post_;         // mode 后处理（SELF/SHIFT/AVG）
                    datum_t<> datum_;          // 量加权 mid 偏离样本窗口
            };
        }
    }
}

#endif
