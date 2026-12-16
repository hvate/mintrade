/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_server_t 实现 — PULL 订阅转发 + PUB 行情扇出。
 */
#include "channel_t.h"
#include "md_server_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"

#include <set>
#include <exception>

using namespace zmq;
using namespace ploutus::i;
using ploutus::log::logger_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;

using proto_msg_t = ploutus::protobuf::msg_t;

class md_server_t::server_imp_t
{
    private:
        // 实现 receptor_i：接收本地 exchange 的 ACK_MKT/PUB_MKT，转成 ZMQ 帧广播。
        // mutex_ 保护 publisher_ 发送（exchange 回调可能与 PULL 线程并发）。
        class fanout_t final : public receptor_i
        {
            public:
                fanout_t(const std::string& pub_addr)
                  : publisher_(pub_addr, channel_t::PUBLISHER, true)
                {
                }

                virtual void recv(const proto_msg_t& rsp) override
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    std::string data;

                    switch(rsp.type)
                    {
                        case proto_msg_t::ACK_MKT:
                            static_cast<const subscription_result_t*>(rsp.buf)->SerializeToString(&data);
                            publisher_.send(msg_t::SUBSCRIBE_RSP, data.c_str(), data.size());
                            break;

                        case proto_msg_t::PUB_MKT:
                            static_cast<const market_data_t*>(rsp.buf)->SerializeToString(&data);
                            publisher_.send(msg_t::MARKET_DATA, data.c_str(), data.size());
                            break;

                        default:
                            PLOUTUS_UNREACHABLE("zmq::md_server_t::fanout_t: unexpected msg type {}", rsp.type);
                    }
                }

            private:
                std::mutex mutex_;
                channel_t publisher_;
        };

        // PULL 服务端：收 SUBSCRIBE_REQ，首次见到的合约向 exchange 注册 fanout_。
        // fanout_instrs_ 去重，避免重复 SUB_MKT。
        class puller_t final : public channel_t
        {
            public:
                puller_t(const std::string& svr_addr, const std::string& pub_addr, std::shared_ptr<sender_i> exchange)
                  : channel_t(svr_addr, channel_t::PULLER, true),
                    fanout_(new fanout_t(pub_addr)),
                    exchange_(exchange)
                {
                }

                ~puller_t()
                {
                    term();
                }

                virtual void on_recv(const msg_t& msg, const void* buf, size_t len) final
                {
                    assert(msg == msg_t::SUBSCRIBE_REQ);
                    auto instr = std::string(static_cast<const char*>(buf), len);
                    if (fanout_instrs_.find(instr) != fanout_instrs_.end()) return;

                    fanout_instrs_.insert(instr);
                    subscription_t subscription;
                    subscription.set_name(instr);
                    proto_msg_t req = { proto_msg_t::SUB_MKT, &subscription};
                    exchange_->send(req, fanout_);
                }

            private:
                std::set<std::string> fanout_instrs_;       // 已向 exchange 订阅的合约名，puller 写、on_recv 读
                std::shared_ptr<fanout_t> fanout_;          // exchange 回调目标，同时充当 ZMQ 发布桥
                std::shared_ptr<sender_i> exchange_;        // 本地行情源（replayer/CTP 等）
        };

    public:
        server_imp_t(const std::string& svr_addr, const std::string& pub_addr, std::shared_ptr<ploutus::i::sender_i> exchange)
          : puller_(svr_addr, pub_addr, exchange)
        {
        }

    private:
        puller_t puller_;
};

void md_server_t::send(proto_msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    (void)req;
    (void)receptor;
    PLOUTUS_UNREACHABLE("zmq::md_server_t::send: must not call; subscriptions are driven by ZMQ PULL");
}

md_server_t::md_server_t(const std::string& svr_addr, const std::string& pub_addr, std::shared_ptr<sender_i> exchange)
  : impl_(new server_imp_t(svr_addr, pub_addr, exchange))
{
}

md_server_t::md_server_t(const std::string& addr, std::shared_ptr<sender_i> exchange)
  : md_server_t(addr, addr, exchange)
{
}

md_server_t::~md_server_t()
{
}
