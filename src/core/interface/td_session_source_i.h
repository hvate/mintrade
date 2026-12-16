/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_session_source_i — 柜台把连接状态（连上前置、登录成功 / 失败、断线）推给监听者。
 * Ts 用它在断线期间拒新单、重新登录后核对挂单，并把状态转给策略。
 */
#ifndef __PLOUTUS_I_TD_SESSION_SOURCE_I__
#define __PLOUTUS_I_TD_SESSION_SOURCE_I__

#include "receptor_i.h"

#include <memory>

namespace ploutus
{
    namespace i
    {
        class td_session_source_i
        {
            public:
                virtual ~td_session_source_i() = default;

                /*
                 * 柜台只保存弱引用；状态以 TD_SESSION（td_session_t）推送，可能来自柜台回调线程。
                 * 登记时柜台已有状态的，立即推一次当前状态
                 */
                virtual void set_session_receptor(const std::shared_ptr<receptor_i>& receptor) = 0;
        };
    } // namespace i
} // namespace ploutus

#endif
