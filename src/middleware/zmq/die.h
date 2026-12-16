/*
 * 2026 Hvate
 * All rights reserved.
 *
 * die — ZMQ 底层调用的致命错误处理（libzmq 返回负值或空指针时 exit(1)）。
 *
 * 在整条行情链路中的位置：
 *   channel_t 构造/收发/setsockopt 失败时调用，避免半连接状态下继续推送脏行情。
 *
 * 配置关联：依赖系统 libzmq；无独立 conf 字段。
 *
 * 对比 amqp/utils.h：AMQP 侧用 die_on_amqp_error + PLOUTUS_LOGE，本模块直接 fprintf+exit。
 */
#ifndef __ZMQ_DIE_H__
#define __ZMQ_DIE_H__

namespace zmq
{
    /** libzmq 返回码 < 0 时打印 context 与 errno 并 exit(1)。 */
    void die_on_error(int x, char const* context);
    /** 指针为空时打印 context 与 errno 并 exit(1)；否则原样返回 ptr。 */
    void* die_on_nullptr(void* ptr, char const* context);
}

#endif
