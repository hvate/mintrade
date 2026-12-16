/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_server_t — AMQP 行情服务端：桥接本地 exchange 与 RabbitMQ 订阅/推送。
 *
 * 在整条行情链路中的位置：
 *   上游：CTP/md_replayer 等 exchange 产生 PUB_MKT
 *   → fanout_t::recv 序列化后发 amq.topic/{contract}
 *   控制面：subscriber_t consume amq.direct（body=合约名）
 *   → exchange->send(SUB_MKT, fanout_) 向本地源注册
 *   下游：md_exchange_t 经 topic 收包 → 策略/信号层。
 *
 * 配置关联：PLOUTUS_BUILD_AMQP；broker 四元组与注入的 exchange 指针。
 * 对外 send() 委托 exchange_->send：允许调用方经同一 sender_i 面向本地源订阅（与 ZMQ 版不同）。
 *
 * 详见 demo_amqsvr.cpp、demo_amqsvr_ctp.cpp、mkt.cpp::new_amq_svr。
 */
#ifndef __AMQP_MD_AMQP_T__
#define __AMQP_MD_AMQP_T__

#include "ploutus/interface/sender_i.h"

#include <memory>
#include <string>

namespace amqp
{
    /**
     * AMQP 行情广播站：监听 direct 订阅请求，向 topic 推送 tick。
     *
     * 生命周期（新客户端订阅 rb2501）：
     *   1. subscriber consume amq.direct，body="rb2501"
     *   2. fanout_instrs_ 去重后 exchange->send(SUB_MKT, fanout_)
     *   3. exchange PUB_MKT → fanout produce AMQ_TOPIC/rb2501
     *   4. 远端 md_exchange_t 收包并 recv(PUB_MKT)
     */
    class md_server_t final : public ploutus::i::sender_i
    {
        public:
            md_server_t(const std::string& host, const int& port, const std::string& user, const std::string& password, std::shared_ptr<ploutus::i::sender_i> exchange);
            md_server_t(const md_server_t&) = delete;
            md_server_t& operator = (const md_server_t&) = delete;
            ~md_server_t();
            /** 透传至本地 exchange（如调用方需直接向 CTP/replayer SUB_MKT）。 */
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) final;

        private:
            class server_imp_t;
            std::unique_ptr<server_imp_t> impl_;
    };
}

#endif
