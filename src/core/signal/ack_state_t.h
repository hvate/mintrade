/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ack_state_t — calc_t / map_reducer_t 登记订阅者时的应答状态。
 *
 * 登记只改账本、不回调；已经有结论（接受或拒绝）时由调用方放掉自己的锁之后再把 ACK 交给订阅者，
 * 订阅者在 ACK 回调里再订阅、退订都不会撞上持锁回调。
 */
#ifndef __PLOUTUS_SIGNAL_ACK_STATE_T__
#define __PLOUTUS_SIGNAL_ACK_STATE_T__

namespace ploutus
{
    namespace signal
    {
        /* 登记后的应答：kPending 等上游结论到了统一回；kAccepted / kRejected 由调用方放锁后回。 */
        enum class ack_state_t
        {
            kPending,
            kAccepted,
            kRejected
        };
    }
}

#endif
