/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */

#include <cstdint>
#ifndef __ZMQ_KEY_T__
#define __ZMQ_KEY_T__

namespace zmq
{
    enum class msg_t: uint32_t
    {
        INVALID = 0,
        SUBSCRIBE_REQ = 1,
        SUBSCRIBE_RSP = 2,
        MARKET_DATA = 3
    };

    enum class md_t: uint32_t
    {
        L2_DATA_ALL = 0,
        L1_SNAPSHOT = 1,
        L2_SNAPSHOT = 2,
        L2_BEST_ORDER = 4,
        L2_TRADE = 8,
        L2_ORDER = 10
    };
}

#endif

