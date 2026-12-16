/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ret_t — 收益率因子：lastprice 或 mid 在 len 秒窗口内的收益率（SHIFT 语义，keep_extra=1）。
 * signals.conf var=return，field 选 LAST/MID。详见 README §4.4。
 */
#ifndef __PLOUTUS_SIGNAL_RET_T__
#define __PLOUTUS_SIGNAL_RET_T__

#include "datum_t.h"
#include "algorithm_i.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * 收益率因子：field（LAST/MID）在 len 窗口首尾对数收益。
             * keep_extra 固定 1，语义同 SHIFT；无 post_func。
             */
            class ret_t final : public algorithm_i
            {
                public:
                    /*
                     * @param field_func  LAST 或 MID 价格提取
                     * @param seconds     len 秒；内部 datum_ keep_extra 固定为 1
                     */
                    ret_t(field_func_t field_func, int64_t seconds);

                    /* 有效 md：field_func(md) 写入 datum_；无效则跳过。 */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* 委托 datum_.is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }

                    /*
                     * 前置：is_ready() 且 datum_ 非空。
                     * @return 1000 * log(back.val / front.val)，首尾价格比的对数收益（基点尺度）。
                     */
                    virtual double get_val() override;

                private:
                    field_func_t field_func_;  // LAST 或 MID 价格提取
                    datum_t<> datum_;          // keep_extra=1；首尾 log 收益用 front/back.val
            };
        }
    }
}
#endif
