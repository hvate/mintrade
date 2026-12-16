/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_recovery_i — 通过柜台查询恢复原订单的回报。
 */
#ifndef __PLOUTUS_I_ORDER_RECOVERY_I__
#define __PLOUTUS_I_ORDER_RECOVERY_I__

#include "receptor_i.h"

#include <cstdint>
#include <string>

namespace ploutus
{
    namespace i
    {
        class order_recovery_i
        {
            public:
                virtual ~order_recovery_i() = default;
                virtual void reconcile_order(uint64_t td_id, const std::string& session,
                    const std::string& contract, const std::shared_ptr<receptor_i>& receptor) = 0;
        };
    } // namespace i
} // namespace ploutus

#endif
