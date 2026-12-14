/*
 * 2026 Hvate
 * All rights reserved.
 *
 * msg_t — ploutus 全链路统一消息信封（type + buf 指针）。
 *
 * 约定：
 *   - type 决定 buf 指向的 protobuf 结构（见 docs/PROTOBUF.md、docs/SENDER_RECEPTOR.md）
 *   - buf 通常为已解析的 C++ protobuf 对象地址，生命周期由发送方/栈帧管理
 *   - 类型码按子系统分段：MD 0x0xxx、TD 0x1xxx、SS 0x2xxx、TS 0x3xxx（预留）
 */
#ifndef __PLOUTUS_PROTOBUF_MSG_T__
#define __PLOUTUS_PROTOBUF_MSG_T__

namespace ploutus
{
    namespace protobuf
    {
        /* 轻量信封：不含序列化，仅类型码 + payload 指针。 */
        struct msg_t
        {
            enum
            {
                // ── 行情 MD（0x0000–0x0fff）────────────────────────────
                SUB_MKT = 0x0000,  /// 订阅行情
                ACK_MKT = 0x0001,  /// 订阅确认
                PUB_MKT = 0x0002,  /// 行情推送（market_data_t）
                UNS_MKT = 0x0003,  /// 退订行情
                AKU_MKT = 0x0004,  /// 退订确认

                // ── 交易 TD（0x1000–0x1fff）────────────────────────────
                PLC_ORD = 0x1000,     /// 下单（place_order_t）
                BAT_PLC_ORD = 0x1100, /// 批量下单（batch_place_order_t；FTDC 柜台逐笔按 PLC_ORD 发）
                ABT_ORD = 0x1001,     /// 按策略 local_id 撤单
                EXT_ABT = 0x1002,     /// 按柜台 exch_id 撤单
                ORD_STS = 0x1003,     /// 委托回报（order_result_t）

                // 以下查询类并非所有 td 均实现（ctp、部分 rem 等）
                QUE_ORD = 0x1004,         /// 查询请求（query_order_t；持仓/资金/合约等，init_query 使用）     
                DEPTH_STS = 0x1005,       /// 深度查询结果
                POS_STS = 0x1006,         /// 持仓查询（query_position_t）
                INSTR_STS = 0x1007,       /// 合约查询
                COMIS_STS = 0x1008,       /// 手续费查询
                PLCORD_STS = 0x1009,      /// 报单查询
                CUSCAP_STS = 0x1010,      /// 资金查询
                MONEY_TRANS_ORD = 0x1011, /// 银证转账（仅股票）
                TD_SESSION = 0x1012,      /// 柜台连接状态（td_session_t）：Td → Ts → 策略
                PRC_LMT = 0x1013,         /// 当日涨跌停价（price_limit_t）：策略 → Ts，只在变化时发

                // ── 信号 SS（0x2000–0x2fff）────────────────────────────
                SUB_SIG = 0x2000,  /// 订阅因子
                ACK_SIG = 0x2001,  /// 因子订阅确认
                PUB_SIG = 0x2002,  /// 因子推送（signal_t）
                SUB_SYM = 0x2003,  /// 订阅合约：Ss 代发 SUB_MKT，回 ACK_MKT + PUB_MKT
                UNS_SIG = 0x2004,  /// 退订因子
                AKU_SIG = 0x2005,  /// 退订因子确认
                UNS_SYM = 0x2006,  /// 退订合约行情
                // ── 策略 TS（0x3000–0x3fff，预留）──────────────────────
                // TODO
                // SUB_STR = 0x3000,
                // ACK_STR= 0x3001,
            } type;

            void* buf;  /// 指向与 type 对应的 protobuf 对象
        };
    }
}

#endif
