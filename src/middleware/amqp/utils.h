/* vim:set ft=c ts=2 sw=2 sts=2 et cindent: */

#ifndef librabbitmq_examples_utils_h
#define librabbitmq_examples_utils_h

/*
 * 2026 Hvate — mintrade 适配层注释
 *
 * utils — rabbitmq-c 示例工具：连接失败时 LOGE + exit，供 channel_t 构造与 RPC 校验。
 *
 * 在整条行情链路中的位置：
 *   channel_t 登录/开 channel/declare/bind/consume 各步调用 die_on_amqp_error；
 *   与 zmq/die.h 对称，保证 broker 不可达时进程立即退出而非静默丢行情。
 *
 * amqp_dump / now_microseconds / microsleep 保留自上游示例，当前 middleware 未使用。
 */

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>

namespace amqp
{
    /** 格式化日志后 exit(1)，用于 socket 创建等无 AMQP reply 的失败。 */
    void die(const char *fmt, ...);
    /** C API 返回负值时 LOGE 并 exit(1)。 */
    void die_on_error(int x, char const *context);
    /**
     * 检查 amqp_rpc_reply_t；NORMAL 返回，否则按 reply_type 打 LOGE 后 exit(1)。
     * channel_t 每次 declare/bind/publish/consume 后必须调用。
     */
    void die_on_amqp_error(::amqp_rpc_reply_t x, char const *context);

    /** 十六进制 dump 缓冲（调试用，LOGD 输出）。 */
    void amqp_dump(void const *buffer, size_t len);

    uint64_t now_microseconds(void);
    void microsleep(int usec);
}

#endif
