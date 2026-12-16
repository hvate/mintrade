/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ref_source_i — 柜台适配器在发单前预取下一笔报单的柜台单号（CTP 的 OrderRef）。
 * Ts 拿到单号后把它和下单写进同一行流水、落盘一次再发单，不用等 Td 的 NEW 回报再补写一行单号。
 */
#ifndef __PLOUTUS_I_ORDER_REF_SOURCE_I__
#define __PLOUTUS_I_ORDER_REF_SOURCE_I__

#include <cstdint>
#include <string>

namespace ploutus
{
    namespace i
    {
        class order_ref_source_i
        {
            public:
                virtual ~order_ref_source_i() = default;

                /*
                 * 预取下一笔报单的柜台单号，随后那笔 PLC_ORD 的 place_order_t.td_ref 须原样带上它。
                 * 预取之后到发出之前，有别的发单方先发了更大的单号，或者柜台重新登录换了会话，Td 按发送失败本地拒单。
                 * @param td_id 柜台单号（CTP OrderRef 的数值）
                 * @param session 下单会话（交易日/FrontID/SessionID），和回报里的 broker_session 同一写法；传入的串会被覆盖，可复用
                 * @return 未登录、取不到时返回 false，这笔单由 Td 自己分配单号
                 */
                virtual bool reserve_order_ref(uint64_t& td_id, std::string& session) = 0;
        };
    } // namespace i
} // namespace ploutus

#endif
