/*
 * 2026 Hvate
 * All rights reserved.
 *
 * channel_t — libzmq 套接字封装：绑定/连接、收发线程、SUB 前缀过滤。
 *
 * 在整条行情链路中的位置：
 *   md_server_t：PULL（收 SUBSCRIBE_REQ）+ PUBLISHER（发 MARKET_DATA/SUBSCRIBE_RSP）；
 *   md_exchange_t：PUSH（发 SUBSCRIBE_REQ）+ SUBSCRIBER（收 MARKET_DATA，filter 帧头前缀）。
 *   上层不直接操作 zmq_socket，经本类 send/on_recv 与 msg_t 帧协议交互。
 *
 * 配置关联：
 *   - addr：ipc:// 或 tcp:// 端点，与 PLOUTUS_ZMQ_*_ADDR 一致；
 *   - is_svr=true 时 bind（PUB/PULL），false 时 connect（SUB/PUSH）。
 *
 * 详见 msg_t.h（帧头枚举）、die.h（错误退出）、md_server_t / md_exchange_t。
 */
#ifndef __ZMQ_CHANNEL_T__
#define __ZMQ_CHANNEL_T__

#include "msg_t.h"
#include <memory>
#include <thread>
#include <string>

namespace zmq
{
    /**
     * 单端 ZMQ 通道：一种 socket 类型 + 可选后台收包线程。
     *
     * 何时使用：
     *   - PUBLISHER/PULLER + is_svr=true：md_server_t 服务端监听；
     *   - SUBSCRIBER/PUSHER + is_svr=false：md_exchange_t 客户端连远端。
     *
     * 收包生命周期（SUB/PULL 模式）：
     *   1. 构造时 spawn do_thread，循环 do_recv 读满多帧消息
     *   2. 首 sizeof(uint32_t) 字节解析为 msg_t（小端转本机）
     *   3. 余下字节交给子类 on_recv；默认实现 PLOUTUS_UNREACHABLE
     *   4. term() → zmq_ctx_term → join 线程
     *
     * 示例（SUB 只收 MARKET_DATA）：
     *   filter(msg_t::MARKET_DATA) 设置 ZMQ_SUBSCRIBE 前缀为帧头字节序列。
     */
    class channel_t
    {
        public:
            enum mode_t
            {
                PUSHER,      // 客户端发 SUBSCRIBE_REQ
                PULLER,      // 服务端收 SUBSCRIBE_REQ
                PUBLISHER,   // 服务端广播行情/订阅响应
                SUBSCRIBER   // 客户端收 MARKET_DATA（可 filter 帧头）
            };

        public:
            /**
             * @param addr   ZMQ 端点字符串
             * @param mode   四种 socket 角色之一
             * @param is_svr true=bind，false=connect；SUB 不可 bind，PUB 不可 connect
             */
            channel_t(const std::string& addr, mode_t mode, bool is_svr);
            channel_t(const channel_t&) = delete;
            channel_t& operator = (const channel_t&) = delete;
            ~channel_t();

            /** 停止收包线程：zmq_ctx_term 使阻塞 recv 返回后 join。 */
            void term();
            /** 裸字节发送；more=true 表示还有后续帧（多帧消息中间段）。 */
            void send(const void* buf, size_t len, bool more = false);
            /**
             * 收包回调；子类必须 override（md_subscriber_t、puller_t 等）。
             * @param msg  已转为本机序的帧头
             * @param buf  帧体指针（不含帧头）
             * @param len  帧体长度
             */
            virtual void on_recv(const msg_t& msg, const void* buf, size_t len);
            /** SUB 模式：按 msg_t（+ 可选 body 前缀）注册 ZMQ_SUBSCRIBE 过滤。 */
            void filter(const msg_t& msg, const void* buf = nullptr, size_t len = 0);
            /** SUB 模式：取消对应前缀订阅。 */
            void unfilter(const msg_t& msg, const void* buf = nullptr, size_t len = 0);
            /**
             * 先发小端 uint32 帧头（msg），再发 body；more 控制 body 后是否还有帧。
             * 副作用顺序：native_to_little_inplace(head) → send(head, more=true) → send(body, more)。
             */
            void send(const msg_t& msg, const void* buf, size_t len, bool more = false); 

        private:
            channel_t(const std::string& addr, int type, bool is_svr);
            void do_thread();
            int do_recv();

        private:
            void* ctx_;                              // zmq_ctx，构造时 new，析构 destroy
            void* sock_;                             // zmq_socket；收线程结束后置 nullptr
            std::unique_ptr<uint8_t[]> buf_;         // 收包缓冲，仅 SUB/PULL 分配，上限 UINT16_MAX
            std::unique_ptr<std::thread> thread_;    // do_thread；仅 SUB/PULL 创建
    };
}
#endif
