/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifndef __PLOUTUS_PROTOBUF_MSG_T__
#define __PLOUTUS_PROTOBUF_MSG_T__

namespace ploutus
{
    namespace protobuf
    {
        struct msg_t
        {
            enum
            {
                // MD start at 0x0000;
                SUB_MKT = 0x0000,
                ACK_MKT = 0x0001,
                PUB_MKT = 0x0002,
                UNS_MKT = 0x0003, /// Unsubscribe market data;
                AKU_MKT = 0x0004, /// Ack unsubscribe market data;
                // TD start at 0x1000;
                PLC_ORD = 0x1000,
                BAT_PLC_ORD = 0x1100, // only supported in WIND td
                ABT_ORD = 0x1001,  //internal cancel with local_id
                EXT_ABT = 0x1002,  //external cancel with exch_id
                ORD_STS = 0x1003,  //order_result_t
                // XXX: QUERY is not gernally supported.
                // XXX: The following is only valid for some td
                // XXX: (ctp, partial rem).
                QUE_ORD = 0x1004,
                DEPTH_STS = 0x1005, //query_depth_result
                POS_STS = 0x1006,   //query_position_t
                INSTR_STS = 0x1007, //query_instrument_result
                COMIS_STS = 0x1008, //query_commission_result
                PLCORD_STS = 0x1009,//query_placeorder_t
                CUSCAP_STS = 0x1010,//query_customercapital_t
                MONEY_TRANS_ORD = 0x1011, // money transfer, FOR STOCK ONLY!
                // SS start at 0x2000;
                SUB_SIG = 0x2000,
                ACK_SIG = 0x2001,
                PUB_SIG = 0x2002,
                SUB_SYM = 0x2003, /// would reply ack_mkt and pub_mkt
                UNS_SIG = 0x2004, /// Unsubscribe signal
                AKU_SIG = 0x2005, /// Ack unsubscribe signal
                UNS_SYM = 0x2006, /// Unsubscribe symbol
                // TS start at 0x3000;
                /* TODO
                SUB_STR = 0x3000,
                ACK_STR= 0x3001,
                */
            } type;

            void* buf;
        };
    }
}

#endif
