/* vim:set ft=c ts=2 sw=2 sts=2 et cindent: */
#ifndef librabbitmq_examples_utils_h
#define librabbitmq_examples_utils_h

/*
 * ***** BEGIN LICENSE BLOCK *****
 * Version: MIT
 *
 * Portions created by Alan Antonuk are Copyright (c) 2012-2013
 * Alan Antonuk. All Rights Reserved.
 *
 * Portions created by VMware are Copyright (c) 2007-2012 VMware, Inc.
 * All Rights Reserved.
 *
 * Portions created by Tony Garnock-Jones are Copyright (c) 2009-2010
 * VMware, Inc. and Tony Garnock-Jones. All Rights Reserved.
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell copies
 * of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
 * BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
 * ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 * ***** END LICENSE BLOCK *****
 */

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
