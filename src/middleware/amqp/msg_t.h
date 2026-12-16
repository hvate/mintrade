/*
 * 2026 Hvate
 * All rights reserved.
 *
 * msg_t — RabbitMQ 消息信封封装（body + basic properties）。
 *
 * 在整条行情链路中的位置：
 *   channel_t::produce / consumer_i::consume 与 rabbitmq-c 之间的类型适配层；
 *   md_server_t 将 PUB_MKT 序列化进 body_t 发到 amq.topic；
 *   md_exchange_t 从 consume 取出 body 反序列化为 market_data_t。
 *
 * 配置关联：PLOUTUS_BUILD_AMQP；broker 连接参数由 channel_t 构造传入。
 *
 * 详见 channel_t.h、tests/middleware/amqp/msg_t_test.cpp。
 */
#ifndef __AMQP_MSG_T__
#define __AMQP_MSG_T__

#include <rabbitmq-c/amqp.h>

namespace amqp
{
    /**
     * AMQP basic.publish / basic.deliver 的统一 C++ 视图。
     *
     * 何时使用：
     *   - 发布：msg_t(body_t(contract_bytes), &prop) 经 channel_t::produce；
     *   - 消费：msg_t(amqp_message_t) 从 envelope 构造，get_body().get 取 protobuf 字节。
     *
     * 示例（推送 rb2501 快照）：
     *   market_data_t md; md.SerializeToString(&s);
     *   produce(AMQ_TOPIC, "rb2501", msg_t(body_t(s.data(), s.size())));
     */
    class msg_t
    {
        public:
            /**
             * 消息属性子集；当前仅封装 delivery_mode（持久化）。
             * to_amqp() 在 _flags==0 时返回 nullptr，表示不附带属性帧。
             */
            class prop_t
            {
                public:
                    enum key_t
                    {
                        PERSISTENT   // 对应 AMQP_BASIC_DELIVERY_MODE_FLAG，value=true → delivery_mode=2
                    };

                public:
                    prop_t();
                    prop_t(const prop_t* const prop);
                    prop_t(const amqp_basic_properties_t& prop);
                    const amqp_basic_properties_t* to_amqp() const;
                    void set(const key_t& key, bool enabled, bool value = true);
                    void get(const key_t& key, bool& enabled, bool& value) const;

                private:
                    bool is_null() const;

                private:
                    amqp_basic_properties_t amqp_prop_;  // rabbitmq-c 原生属性；set/get 读写
            };

            /**
             * 消息体：仅持有指针与长度，不拷贝内容。
             * 调用方须保证 content 在 produce 完成前有效（通常为栈上 std::string 或序列化缓冲）。
             */
            class body_t
            {
                public:
                    body_t(const void* const content = nullptr, const size_t& len = 0);
                    body_t(const amqp_bytes_t& body);
                    amqp_bytes_t to_amqp() const;
                    void get(const void* &content, size_t& len) const;
                    void set(const void* const content, const size_t& len);

                private:
                    size_t len_;
                    const void* content_;
            };

            body_t get_body() const;
            prop_t get_prop() const;
            msg_t(const amqp_message_t& msg);
            void set_body(const body_t& body);
            void set_prop(const prop_t* const prop);
            msg_t(const body_t& body, const prop_t* const prop = nullptr);

        private:
            body_t body_;
            prop_t prop_;
    };
}

#endif
