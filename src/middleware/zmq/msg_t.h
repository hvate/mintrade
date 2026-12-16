/*
 * 2026 Hvate
 * All rights reserved.
 *
 * msg_t / md_t — ZMQ 行情传输层的线协议枚举。
 *
 * 在整条行情链路中的位置：
 *   md_server_t（PUB/PULL）← protobuf msg_t::ACK_MKT / PUB_MKT
 *   → channel_t::send(msg_t, body) 小端 uint32 帧头 + protobuf 序列化体
 *   → md_exchange_t（SUB/PUSH）on_recv 解析帧头 → 反序列化 market_data_t
 *   → md_monitor_t::find_receptors → receptor::recv(PUB_MKT)。
 *
 * 配置关联：
 *   - PLOUTUS_BUILD_ZMQ：CMake 选项，启用本目录与 src/python/mkt.cpp new_zmq_md/new_zmq_svr；
 *   - 端点：PLOUTUS_ZMQ_PUB_ADDR / PLOUTUS_ZMQ_SVR_ADDR（默认 ipc://zmq_pub、ipc://zmq_svr）。
 *
 * 详见 demo_zmqsvr.cpp、demo_zmqmd.cpp、tests/middleware/zmq/。
 */
#ifndef __ZMQ_KEY_T__
#define __ZMQ_KEY_T__

#include <stdint.h>

namespace zmq
{
    /**
     * ZMQ 多帧消息的第一帧类型标识（channel_t 序列化为小端 uint32）。
     *
     * 生命周期（订阅一次）：
     *   1. md_exchange_t 经 PUSH 发 SUBSCRIBE_REQ + 合约名字符串
     *   2. md_server_t PULL 收到后向 exchange 发 SUB_MKT，回 ACK 时发 SUBSCRIBE_RSP
     *   3. 后续 tick 均以 MARKET_DATA 帧头 + market_data_t 序列化体广播
     */
    enum class msg_t: uint32_t
    {
        INVALID = 0,
        SUBSCRIBE_REQ = 1,   // 客户端 → 服务端：请求订阅某合约（body=合约名）
        SUBSCRIBE_RSP = 2,   // 服务端 → 客户端：订阅确认（body=subscription_result_t）
        MARKET_DATA = 3      // 服务端 → 客户端：行情推送（body=market_data_t）
    };

    /**
     * 行情数据类型，与 subscription_t.data_type 及路由键后缀一致。
     *
     * md_exchange_t::encode_instrs 将订阅展开为「合约.类型」键（L2_DATA_ALL 拆成四路）；
     * on_recv 按 market_data 字段推断类型并路由到对应 receptor。
     *
     * 示例（订阅 rb2501 L2_DATA_ALL）：
     *   注册 rb2501.2 / rb2501.4 / rb2501.8 / rb2501.10 四个 instr 键。
     */
    enum class md_t: uint32_t
    {
        L2_DATA_ALL = 0,     // 订阅时展开为下方四种 L2 类型
        L1_SNAPSHOT = 1,     // 无 L2 字段时的默认快照
        L2_SNAPSHOT = 2,     // bid_size()>5 时判定
        L2_BEST_ORDER = 4,   // 带 l2_best_order 字段时判定
        L2_TRADE = 8,        // 带 l2_trade 字段时判定
        L2_ORDER = 10        // 带 l2_order 字段时判定
    };
}

#endif
