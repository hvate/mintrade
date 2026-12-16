/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_owner_name_i — 下单方的稳定名字（通常为策略名）。
 * Ts 把名字写进订单流水；重启后策略按名字认领上次运行留下的订单和持仓。
 * 不实现此接口的下单方，订单照常处理，但重启后无法被认领。
 */
#ifndef __PLOUTUS_I_ORDER_OWNER_NAME_I__
#define __PLOUTUS_I_ORDER_OWNER_NAME_I__

#include <string>

namespace ploutus
{
    namespace i
    {
        class order_owner_name_i
        {
            public:
                virtual ~order_owner_name_i() = default;
                virtual std::string order_owner_name() const = 0;
        };
    } // namespace i
} // namespace ploutus

#endif
