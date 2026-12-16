/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — AMQP 行情客户端：实现 sender_i，经 RabbitMQ 订阅并接收 PUB_MKT。
 *
 * 在整条行情链路中的位置：
 *   下游（TickDumper、策略 SUB_MKT）
 *   → send(SUB_MKT) 本类
 *   → up_channel produce amq.direct（body=合约名，通知 md_server 订阅）
 *   → down_channel consume amq.topic/{contract}
 *   → md_listener 解析 market_data_t → md_monitor_t::find_receptors(contract)
 *   → receptor::recv(PUB_MKT)。
 *
 * 配置关联：PLOUTUS_BUILD_AMQP；broker host/port/user/password；threads 默认 0（按 CPU 核数）。
 * Python/C++ 入口：mkt.cpp::new_amq_md、demo_amqmd.cpp。
 * 对比 zmq::md_exchange_t：AMQP 以合约名作 routing key，不拆 L2 子类型后缀。
 */
#ifndef __AMQP_MD_EXCHANGE_T__
#define __AMQP_MD_EXCHANGE_T__

#include "ploutus/interface/sender_i.h"

#include <memory>
#include <string>

namespace amqp
{
    /**
     * AMQP 行情订阅端；对外只处理 SUB_MKT。
     *
     * 生命周期（订阅 rb2501）：
     *   1. register_receptor("rb2501", receptor)
     *   2. 若首次：down_channel.add_consumer(AMQ_TOPIC, "rb2501", listener)
     *   3. up_channel.produce(AMQ_DIRECT, "", body="rb2501") 通知服务端
     *   4. consume 收到行情 → 线程池 dispatch PUB_MKT 给已注册 receptor
     */
    class md_exchange_t final : public ploutus::i::sender_i
    {
        public:
            md_exchange_t(const std::string& host, const int& port, const std::string& user, const std::string& password, const size_t& threads = 0);
            md_exchange_t(const md_exchange_t&) = delete;
            md_exchange_t& operator = (const md_exchange_t&) = delete;
            ~md_exchange_t();

            /**
             * 仅处理 SUB_MKT；req.buf 为 subscription_t*，使用 name() 作合约键与 routing key。
             * 副作用：register_receptor + 可能 add_consumer + produce 订阅通知。
             */
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) final;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
