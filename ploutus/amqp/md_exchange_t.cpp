/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_exchange_t.h"
#include "channel_t.h"
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>
#include <ploutus/utils/lf_thread_pool.h>
#include <ploutus/exchange/md_monitor_t.h>
#include <memory>
#include <set>
#include <string>
#include <cassert>
#include <utility>

using namespace amqp;
using namespace std;
using namespace ploutus::utils;
using namespace ploutus::exchange;
using namespace ploutus::i;

using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using proto_msg_t = ploutus::protobuf::msg_t;

namespace
{
    typedef pair<shared_ptr<market_data_t>, shared_ptr<receptor_i>> context_t;
}

class md_exchange_t::exchange_imp_t
{
private:
    class md_listener_t final :
        public channel_t::consumer_i,
        public lf_thread_pool<context_t>,
        public md_monitor_t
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
            string data(static_cast<const char *>(content),len); 
            shared_ptr<market_data_t> market_data(new market_data_t);
            market_data->ParseFromString(data);
            for (auto receptor : find_receptors(market_data->contract()))
            {
                notify_task(make_pair(market_data, receptor));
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
    exchange_imp_t(
        const string & host,
        const int & port,
        const string & user,
        const string & password,
        const size_t & threads)
        : up_channel_(host, port, user, password),
        down_channel_(host, port, user, password),
        listener_(new md_listener_t(threads))
    {
    }
    void send(
            ploutus::protobuf::msg_t & req,
            shared_ptr<receptor_i> recptor)
    {
        assert(req.type == ploutus::protobuf::msg_t::SUB_MKT);
        const auto & subscription
            = *static_cast<subscription_t*>(req.buf);
        auto & instr = subscription.name();
        listener_->register_receptor(instr, recptor);
        if (listened_instrs_.find(instr) == listened_instrs_.end())
        {
            listened_instrs_.insert(instr);
            down_channel_.add_consumer(
                channel_t::AMQ_TOPIC,
                instr.c_str(),
                listener_);
        }
        up_channel_.produce(
            channel_t::AMQ_DIRECT,
            "",
            msg_t(msg_t::body_t(instr.c_str(), instr.length())));
    }
    ~exchange_imp_t()
    {
    }
private:
    channel_t up_channel_;
    channel_t down_channel_;
    shared_ptr<md_listener_t> listener_;
    set<string> listened_instrs_;
};

void md_exchange_t::send(ploutus::protobuf::msg_t & req, shared_ptr<receptor_i> recptor)
{
    impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(
	const string & host,
    const int & port,
	const string & user,
    const string & password,
    const size_t & threads)
    : impl_(new exchange_imp_t(host, port, user, password, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
