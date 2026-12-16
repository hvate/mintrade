/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_server_t — ZMQ 行情服务端：桥接本地 exchange 与远端 ZMQ 客户端。
 *
 * 在整条行情链路中的位置：
 *   上游：CTP/md_replayer 等 sender_i（exchange）产生 ACK_MKT / PUB_MKT
 *   → 本类 fanout_t::recv 序列化后经 PUBLISHER 发 SUBSCRIBE_RSP / MARKET_DATA
 *   下游：PULL 收 SUBSCRIBE_REQ → 向 exchange 发 SUB_MKT（subscription.name=合约名）
 *   → 客户端 md_exchange_t 收包后分发给策略/信号层。
 *
 * 配置关联：
 *   - svr_addr：PULL 绑定，收订阅请求；pub_addr：PUB 绑定，推行情；
 *   - exchange：构造注入的本地行情源（与 demo_zmqsvr 中 md_replayer 或 CTP 一致）。
 *
 * 对外 send() 不可调用：服务端角色不由外部 SUB_MKT 驱动，订阅由 PULL 触发；误调 PLOUTUS_LOGE + std::terminate。
 * 详见 demo_zmqsvr.cpp、demo_zmqsvr_ctp.cpp、mkt.cpp::new_zmq_svr。
 */
#ifndef __ZMQ_MD_SERVER_T__
#define __ZMQ_MD_SERVER_T__

#include "ploutus/interface/sender_i.h"

#include <memory>
#include <string>

namespace zmq
{
    /**
     * ZMQ 行情广播站：PULL 收订阅、PUB 推 tick，中间经 protobuf exchange 拉取真实行情。
     *
     * 生命周期（新客户端订阅 rb2501）：
     *   1. PULL 收到 SUBSCRIBE_REQ + "rb2501"
     *   2. fanout_instrs_ 去重后 exchange->send(SUB_MKT, fanout_)
     *   3. exchange 回 ACK_MKT → fanout 发 SUBSCRIBE_RSP
     *   4. 后续 PUB_MKT → fanout 发 MARKET_DATA 给所有已连客户端
     */
    class md_server_t final : public ploutus::i::sender_i
    {
        public:
            /** 单端点：svr_addr 与 pub_addr 相同。 */
            md_server_t(const std::string& addr, std::shared_ptr<ploutus::i::sender_i> exchange);
            /** 双端点：PULL@svr_addr，PUB@pub_addr。 */
            md_server_t(const std::string& svr_addr, const std::string& pub_addr, std::shared_ptr<ploutus::i::sender_i> exchange);
            md_server_t(const md_server_t&) = delete;
            md_server_t& operator = (const md_server_t&) = delete;
            ~md_server_t();

            /** 服务端不实现对外 send；订阅由 puller 收 ZMQ 请求触发。误调用于 Debug/Release 均终止进程。 */
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) final;

        private:
            class server_imp_t;
            std::unique_ptr<server_imp_t> impl_;
    };
}

#endif
