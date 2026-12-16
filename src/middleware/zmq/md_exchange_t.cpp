/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t 实现 — SUB 收包、线程池分发、md_monitor_t 路由。
 */
#include "channel_t.h"
#include "md_exchange_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/dist_thread_pool.h"
#include "ploutus/exchange/md_monitor_t.h"

using namespace zmq;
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
        // ZMQ SUB 收包 + dist_thread_pool（每个 worker 一条 FIFO 有界队列）+ 订阅表。
        // on_recv 在 IO 线程解析 protobuf；handle_task 在 worker 线程调 receptor::recv。
        // 同一路由键（contract.type）固定到同一 worker，保证 tick 顺序。
        class md_subscriber_t final : public channel_t, public dist_thread_pool<context_t>, public md_monitor_t
        {
            private:
                using md_monitor_t::find_receptors;

            public:
                md_subscriber_t(const std::string& sub_addr, const size_t& threads)
                  : channel_t(sub_addr, channel_t::SUBSCRIBER, false)
                {
                    filter(msg_t::MARKET_DATA);
                    for (size_t i = 0; i < ploutus::utils::resolve_worker_count(threads); ++i)
                    {
                        spawn();
                    }
                }

                ~md_subscriber_t()
                {
                    term();
                    kill_all();
                }

                // MARKET_DATA 帧体为 market_data_t 序列化串。
                // 按字段推断 md_t 后缀，拼 instr=contract+"."+type，再 find_receptors 入队。
                virtual void on_recv(const msg_t& msg, const void* buf, size_t len) final
                {
                    assert(buf);
                    assert(msg == msg_t::MARKET_DATA);
                    std::shared_ptr<market_data_t> market_data(new market_data_t);
                    std::string str(static_cast<const char*>(buf), len);
                    market_data->ParseFromString(str);

                    std::string instr;
                    if (market_data->bid_size() > 5)
                    {
                        instr = market_data->contract() + "." + std::to_string(static_cast<int>(md_t::L2_SNAPSHOT));
                    }
                    else if (market_data->has_l2_best_order())
                    {
                        instr = market_data->contract() + "." + std::to_string(static_cast<int>(md_t::L2_BEST_ORDER));
                    }
                    else if (market_data->has_l2_order())
                    {
                        instr = market_data->contract() + "." + std::to_string(static_cast<int>(md_t::L2_ORDER));
                    }
                    else if (market_data->has_l2_trade())
                    {
                        instr = market_data->contract() + "." + std::to_string(static_cast<int>(md_t::L2_TRADE));
                    }
                    else
                    {
                        instr = market_data->contract() + "." + std::to_string(static_cast<int>(md_t::L1_SNAPSHOT));
                    }

                    const size_t key = key_of(instr);
                    for (auto receptor: find_receptors(instr))
                    {
                        notify_task(key, make_pair(market_data, receptor));
                    }
                }

                // worker：构造 PUB_MKT 并同步 recv（与 FTDC/bridge 行情路径一致）。
                virtual void handle_task(context_t context) override final
                {
                    auto& market_data = context.first;
                    auto& receptor = context.second;
                    proto_msg_t msg = { proto_msg_t::PUB_MKT, market_data.get() };
                    receptor->recv(msg);
                }
        };

    public:
        exchange_imp_t(const std::string& sub_addr, const std::string& svr_addr, const size_t& threads)
          : pusher_(new channel_t(svr_addr, channel_t::PUSHER, false)),
            subscriber_(new md_subscriber_t(sub_addr, threads))
        {
        }

        void send(proto_msg_t& req, std::shared_ptr<receptor_i> recptor)
        {
            assert(req.type == proto_msg_t::SUB_MKT);
            const auto& subscription = *static_cast<subscription_t*>(req.buf);

            std::vector<std::string> instrs;
            encode_instrs(subscription, instrs);
            for (const auto& instr : instrs)
            {
                subscriber_->register_receptor(instr, recptor);
            }

            auto& instr = subscription.name();
            assert(instr.size() <= UINT8_MAX);
            pusher_->send(msg_t::SUBSCRIBE_REQ, instr.c_str(), instr.length());
        }

        ~exchange_imp_t()
        {
        }

    private:
        // 将 subscription.data_type 转为 md_monitor 路由键列表。
        // L2_DATA_ALL(0) 展开四路 L2；否则单键 name+"."+type。
        void encode_instrs(const subscription_t& sub, std::vector<std::string>& instrs)
        {
            auto type = sub.data_type();
            std::string name = sub.name();
            if (type == static_cast<int>(md_t::L2_DATA_ALL))
            {
                instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_SNAPSHOT)));
                instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_BEST_ORDER)));
                instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_TRADE)));
                instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_ORDER)));
            }
            else
            {
                instrs.push_back(name + "." + std::to_string(type));
            }
        }

    private:
        std::shared_ptr<channel_t> pusher_;              // 向 svr_addr 发 SUBSCRIBE_REQ
        std::shared_ptr<md_subscriber_t> subscriber_;    // 从 pub_addr 收 MARKET_DATA 并分发
};

void md_exchange_t::send(proto_msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string& sub_addr, const std::string& svr_addr, const size_t& threads)
  : impl_(new exchange_imp_t(sub_addr, svr_addr, threads))
{
}

md_exchange_t::md_exchange_t(const std::string& addr, const size_t& threads)
  : md_exchange_t(addr, addr, threads)
{
}

md_exchange_t::~md_exchange_t()
{
}
