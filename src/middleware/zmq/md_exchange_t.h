/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — ZMQ 行情客户端：实现 sender_i，向远端 md_server 订阅并接收 PUB_MKT。
 *
 * 在整条行情链路中的位置：
 *   下游消费者（TickDumper、calc_t、regression 经 SUB_MKT）
 *   → send(SUB_MKT, subscription_t) 本类
 *   → PUSH SUBSCRIBE_REQ → 远端 md_server_t
 *   ← SUB MARKET_DATA ← md_server_t PUB
 *   → md_monitor_t 按「合约.类型」路由 → receptor::recv(PUB_MKT)。
 *
 * 配置关联：
 *   - PLOUTUS_BUILD_ZMQ、PLOUTUS_ZMQ_PUB_ADDR / PLOUTUS_ZMQ_SVR_ADDR；
 *   - threads 默认 0（按 CPU 核数）：dist_thread_pool 工作线程数，同一 contract.type 固定到一个 worker 保证顺序。
 *
 * Python/C++ 入口：mkt.cpp::new_zmq_md、demo_zmqmd.cpp。
 * 对比 amqp::md_exchange_t：ZMQ 用合约.类型 细粒度路由，AMQP 用合约名作 routing key。
 */
#ifndef __ZMQ_MD_EXCHANGE_T__
#define __ZMQ_MD_EXCHANGE_T__

#include "ploutus/interface/sender_i.h"

#include <memory>
#include <string>

namespace zmq
{
    /**
     * ZMQ 行情订阅端，对外只暴露 send(SUB_MKT)。
     *
     * 生命周期（一次 SUB_MKT）：
     *   1. encode_instrs 展开 data_type（L2_DATA_ALL → 四路键）
     *   2. register_receptor 登记每个 instr → receptor
     *   3. pusher 发 SUBSCRIBE_REQ + subscription.name()
     *   4. 收 MARKET_DATA → 推断 instr → find_receptors → 线程池 dispatch PUB_MKT
     *
     * 示例（订阅 rb2501、L2_SNAPSHOT）：
     *   send({SUB_MKT, &{name:"rb2501", data_type:2}}) → 注册 rb2501.2 → PUSH 请求。
     */
    class md_exchange_t final : public ploutus::i::sender_i
    {
        public:
            /** pub_addr 与 svr_addr 相同时用于单端点简化构造（均 connect）。 */
            md_exchange_t(const std::string& addr, const size_t& threads = 0);
            /** 常规双端点：SUB 连 pub_addr，PUSH 连 svr_addr。 */
            md_exchange_t(const std::string& sub_addr, const std::string& svr_addr, const size_t& threads = 0);
            md_exchange_t(const md_exchange_t&) = delete;
            md_exchange_t& operator = (const md_exchange_t&) = delete;
            ~md_exchange_t();

            /**
             * 仅处理 SUB_MKT；req.buf 为 subscription_t*。
             * 副作用：register_receptor + pusher 发 SUBSCRIBE_REQ（每 receptor 调用一次 send 均会 PUSH）。
             */
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) final;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
