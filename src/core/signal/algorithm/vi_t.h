/*
 * 2026 Hvate
 * All rights reserved.
 *
 * vi_t — 波动因子（Volatility Index）：价格序列逐 tick 波动，可选 std 归一化。
 * signals.conf var=vi。详见 README §4.5。
 */
#ifndef __PLOUTUS_SIGNAL_VI_T__
#define __PLOUTUS_SIGNAL_VI_T__

#include "datum_t.h"
#include "algorithm_i.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * 波动因子：raw_datum_ 算逐 tick 波动，外层 datum_ 经 post 输出（常 ×10000）。
             * 双窗口均就绪才 is_ready()==true。
             */
            class vi_t : public algorithm_i
            {
                public:
                    /*
                     * @param field_func   价格字段
                     * @param post         外层窗口后处理（常含 std 归一化）
                     * @param keep_extra   外层 mode
                     * @param seconds      主 len 秒
                     * @param std_seconds  raw_datum_ 波动估计窗口（秒）
                     */
                    vi_t(field_func_t field_func, post_func_t post, size_t keep_extra, uint64_t seconds, uint64_t std_seconds);

                    /*
                     * 逐 tick 收益率 ret=field/back.px 写入 raw_datum_；就绪后 std 写入外层 datum_。
                     * 双窗口：raw_datum_ 与 datum_ 均须就绪 is_ready() 才为 true。
                     */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* raw_datum_ 与 datum_ 同时 is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return raw_datum_.is_ready() && datum_.is_ready();
                    }

                    /*
                     * @return 10000 * post_(back, front, sum, size)；外层窗口波动指标。
                     */
                    virtual double get_val() override;

                private:
                    struct data_t
                    {
                        uint64_t time;  // exchange 纳秒
                        double val;     // 逐 tick 收益率 ret=field/back.px
                        double px;      // 当 tick 价格；下一 tick 算 ret 用
                    };

                    field_func_t field_func_;   // 价格字段
                    post_func_t post_;          // 外层窗口后处理（常含 std 归一化）
                    datum_t<data_t> raw_datum_; // std_seconds 窗；算 get_sample_standard_deviation
                    datum_t<> datum_;           // 主 len 窗；写入 std 后的波动样本
            };
        }
    }
}

#endif
