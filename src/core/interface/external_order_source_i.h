/*
 * 2026 Hvate
 * All rights reserved.
 *
 * external_order_source_i — 柜台把「非本进程下的委托」回报推给监听者。
 * 外部委托包括：其他终端 / 其他进程 / 本进程上次运行留下的挂单。
 * Ts 用它维护外部挂单簿，供自成交检查使用。
 */
#ifndef __PLOUTUS_I_EXTERNAL_ORDER_SOURCE_I__
#define __PLOUTUS_I_EXTERNAL_ORDER_SOURCE_I__

#include "receptor_i.h"

#include <memory>

namespace ploutus
{
    namespace i
    {
        class external_order_source_i
        {
            public:
                virtual ~external_order_source_i() = default;

                /* 柜台只保存弱引用；回报以 ORD_STS（order_result_t）推送，可能来自柜台回调线程 */
                virtual void set_external_order_receptor(const std::shared_ptr<receptor_i>& receptor) = 0;
        };
    } // namespace i
} // namespace ploutus

#endif
