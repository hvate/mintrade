/*
 * 2026 Hvate
 * All rights reserved.
 *
 * batcher_i — 因子批处理控制接口：start/stop 标记是否合并同 tick 多条 PUB_SIG（见 merger_t、pinger_t）。
 */
#ifndef __PLOUTUS_SIGNAL_BATCHER_I__
#define __PLOUTUS_SIGNAL_BATCHER_I__

namespace ploutus
{
    namespace signal
    {
        class batcher_i
        {
            public:
                /* 进入批合并区间（merger_t merging_count_++ 或 pinger need_ping_）。 */
                virtual void start() = 0;

                /* 退出批合并并 flush（merger stop / pinger bingo 路径）。 */
                virtual void stop() = 0;
        };
    }
}

#endif
