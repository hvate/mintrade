/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "channel_t.h"
#include "md_exchange_t.h"
#include "src/ploutus/utils/lf_thread_pool.h"
#include "src/ploutus/exchange/md_monitor_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include <set>
#include <memory>
#include <string>
#include <utility>
#include <assert.h>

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
}

class md_exchange_t::exchange_imp_t
{
private:
    class md_listener_t final : public channel_t::consumer_i, public lf_thread_pool<context_t>, public md_monitor_t
    {
    private:
        using md_monitor_t::find_receptors;

    public:
        md_listener_t(const size_t & threads)
        {
            for (size_t i = 0; i < threads; ++i)
            {
                spawn();
            }
        }

        ~md_listener_t()
        {
            kill_all();
        }

        virtual void consume(const msg_t & msg) override
        {
            const void * content = nullptr;
            size_t len = 0;
            msg.get_body().get(content, len);
            assert(content);
            std::string data(static_cast<const char *>(content),len); 
            std::shared_ptr<market_data_t> market_data(new market_data_t);
            market_data->ParseFromString(data);
            for (auto receptor : find_receptors(market_data->contract()))
            {
                notify_task(std::make_pair(market_data, receptor));
            }
        }

        virtual void handle_task(context_t context) override
        {
            auto & market_data = context.first;
            auto & receptor = context.second;
            proto_msg_t msg = { proto_msg_t::PUB_MKT, market_data.get() };
            receptor->recv(msg);
        }
    };

public:
    exchange_imp_t(const std::string& host, const int& port, const std::string& user, const std::string& password, const size_t& threads)
        : up_channel_(host, port, user, password), down_channel_(host, port, user, password), listener_(new md_listener_t(threads))
    {
    }

    void send(ploutus::protobuf::msg_t & req, std::shared_ptr<receptor_i> recptor)
    {
        assert(req.type == ploutus::protobuf::msg_t::SUB_MKT);
        const auto & subscription = *static_cast<subscription_t*>(req.buf);
        auto & instr = subscription.name();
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
    channel_t up_channel_;
    channel_t down_channel_;
    std::shared_ptr<md_listener_t> listener_;
    std::set<std::string> listened_instrs_;
};

void md_exchange_t::send(ploutus::protobuf::msg_t & req, std::shared_ptr<receptor_i> recptor)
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
