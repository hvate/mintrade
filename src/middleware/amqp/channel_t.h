/*
 * 2026 Hvate
 * All rights reserved.
 *
 * channel_t — RabbitMQ 连接单 channel：发布、匿名队列消费、路由分发。
 *
 * 在整条行情链路中的位置：
 *   md_server_t：produce 到 amq.topic（行情）、add_consumer 监听 amq.direct（订阅请求）；
 *   md_exchange_t：up_channel produce 到 amq.direct（订阅）、down_channel consume amq.topic（按合约 routing key）。
 *   消息体格式见 msg_t.h；错误处理见 utils.h。
 *
 * 配置关联：
 *   - host 可含 vhost（host/domain/vt，缺省 vt="/"）；
 *   - port/user/password：与 demo_amqsvr、demo_amqmd、mkt.cpp new_amq_* 一致。
 *
 * 内置 exchange 常量：AMQ_DIRECT（控制面）、AMQ_TOPIC（行情面）。
 */
#ifndef __AMQP_CHANNEL_T__
#define __AMQP_CHANNEL_T__

#include "msg_t.h"
#include <map>
#include <mutex>
#include <memory>
#include <thread>
#include <string>
#include <atomic>
#include <utility>
#include <rabbitmq-c/amqp.h>

namespace amqp
{
    /**
     * 单 TCP 连接 + channel 1 的 AMQP 会话；支持多 exchange/route 消费者注册。
     *
     * 生命周期：
     *   1. 构造：TCP 连接 → login → channel_open
     *   2. add_consumer：写入 waiting_consumers_，首次调用时启动 do_thread
     *   3. do_thread：合并 waiting → declare 匿名队列 → bind → basic_consume → 100ms 超时轮询
     *   4. 收到消息按 (exchange, routing_key) 查 consumers_ 分派 consume()
     *   5. 析构：停线程 → 关 channel/connection
     *
     * 示例（订阅 rb2501 行情）：
     *   add_consumer(AMQ_TOPIC, "rb2501", listener) → 自动 bind 同一匿名队列。
     */
    class channel_t
    {
        public:
            class consumer_i
            {
                public:
                    virtual void consume(const msg_t& msg) = 0;
                    virtual ~consumer_i();
            };

        private:
            typedef std::pair<std::string, std::string> exchange_route_t;
            typedef std::map<exchange_route_t, std::shared_ptr<consumer_i>> consumers_t;

        public:
            static const char* const AMQ_DIRECT;  // 订阅请求与控制消息（routing_key 常为空串）
            static const char* const AMQ_TOPIC;   // 行情推送，routing_key=合约名

        public:
            /**
             * @param host  broker 主机，可带 /vhost 后缀
             * @param port  AMQP 端口（通常 5672）
             */
            channel_t(const std::string& host, const int& port, const std::string& user, const std::string& password);
            channel_t(const channel_t&) = delete;
            channel_t& operator = (const channel_t&) = delete;
            ~channel_t();

            /**
             * basic.publish；conn_ 由本对象独占，produce 与 consume 线程共享同一连接。
             * 调用方须保证 msg body 指针在 publish 返回前有效。
             */
            void produce(const char* exchange, const char* route, const msg_t& msg);
            /**
             * 注册消费者；首次调用启动后台线程。
             * 新 (exchange,route) 在 do_thread 中 declare 队列并 bind，已存在则只更新 consumers_ 映射。
             */
            void add_consumer(const char* exchange, const char* route, std::shared_ptr<consumer_i> consumer);

        private:
            void do_add_consumer(const exchange_route_t& key, std::shared_ptr<consumer_i> consumer);
            void do_thread();

        private:
            std::mutex mutex_;
            amqp_connection_state_t conn_;           // rabbitmq-c 连接；构造创建，析构 destroy
            amqp_bytes_t queue_name_;                // 匿名队列名；首次 add_consumer 时 declare，析构 free
            std::shared_ptr<std::thread> thread_;    // do_thread 消费循环
            std::atomic<bool> thread_running_;       // 析构置 false 以退出循环

            consumers_t consumers_;                  // 已 bind 的 exchange+route → consumer
            consumers_t waiting_consumers_;          // add_consumer 暂存，每轮 do_thread swap 后处理
            std::mutex waiting_consumers_mutex_;     // 保护 waiting_consumers_ 与 thread_running_ 启动
    };
}

#endif
