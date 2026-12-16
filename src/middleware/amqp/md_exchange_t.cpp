/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t 实现 — 双 channel（上行订阅通知 + 下行 topic 消费）与线程池分发。
 */

#include "channel_t.h"
#include "md_exchange_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/dist_thread_pool.h"
#include "ploutus/exchange/md_monitor_t.h"

using namespace amqp;
using namespace ploutus::i;
using namespace ploutus::utils;
using namespace ploutus::exchange;

using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using proto_msg_t = ploutus::protobuf::msg_t;

namespace
{
    typedef std::pair<std::shared_ptr<market_data_t>, std::shared_ptr<receptor_i>> context_t;
} // namespace

class md_exchange_t::exchange_imp_t
{
    private:
        // AMQP 消费回调 + 线程池 + md_monitor_t。
        // routing key 即合约名（与 ZMQ 的 contract.type 键不同）。
        // 同一合约固定到同一 worker（dist_thread_pool 按 key 分发），保证 tick 顺序。
        class md_listener_t final : public channel_t::consumer_i, public dist_thread_pool<context_t>, public md_monitor_t
        {
            private:
                using md_monitor_t::find_receptors;

            public:
                md_listener_t(const size_t& threads)
                {
                    for (size_t i = 0; i < ploutus::utils::resolve_worker_count(threads); ++i)
                    {
                        spawn();
                    }
                }

                ~md_listener_t()
                {
                    kill_all();
                }

                // body 为 market_data_t 序列化；按 contract() 查 receptor 并入队。
                virtual void consume(const msg_t& msg) override
                {
                    size_t len = 0;
                    const void* content = nullptr;
                    msg.get_body().get(content, len);
                    assert(content);
                    std::string data(static_cast<const char*>(content),len); 
                    std::shared_ptr<market_data_t> market_data(new market_data_t);
                    market_data->ParseFromString(data);
                    const size_t key = key_of(market_data->contract());
                    for (auto receptor : find_receptors(market_data->contract()))
                    {
                        notify_task(key, std::make_pair(market_data, receptor));
                    }
                }

                virtual void handle_task(context_t context) override
                {
                    auto& market_data = context.first;
                    auto& receptor = context.second;
                    proto_msg_t msg = { proto_msg_t::PUB_MKT, market_data.get() };
                    receptor->recv(msg);
                }
        };

    public:
        exchange_imp_t(const std::string& host, const int& port, const std::string& user, const std::string& password, const size_t& threads)
          : up_channel_(host, port, user, password), down_channel_(host, port, user, password), listener_(new md_listener_t(threads))
        {
        }

        void send(ploutus::protobuf::msg_t& req, std::shared_ptr<receptor_i> recptor)
        {
            assert(req.type == ploutus::protobuf::msg_t::SUB_MKT);
            const auto& subscription = *static_cast<subscription_t*>(req.buf);
            auto& instr = subscription.name();
            listener_->register_receptor(instr, recptor);
            if (listened_instrs_.find(instr) == listened_instrs_.end())
            {
                listened_instrs_.insert(instr);
                down_channel_.add_consumer(channel_t::AMQ_TOPIC, instr.c_str(), listener_);
            }

            up_channel_.produce(channel_t::AMQ_DIRECT, "", msg_t(msg_t::body_t(instr.c_str(), instr.length())));
        }

        ~exchange_imp_t()
        {
        }

    private:
        channel_t up_channel_;                       // 发订阅通知到 amq.direct
        channel_t down_channel_;                     // 从 amq.topic 收行情（独立连接，避免 publish 阻塞 consume）
        std::set<std::string> listened_instrs_;      // 已 add_consumer 的合约，send 写
        std::shared_ptr<md_listener_t> listener_;    // 共享 consumer 实例，按 contract 分发
};

void md_exchange_t::send(ploutus::protobuf::msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string& host, const int& port, const std::string& user, const std::string& password, const size_t& threads)
  : impl_(new exchange_imp_t(host, port, user, password, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
