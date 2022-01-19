/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_server_t.h"
#include "channel_t.h"
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>
#include <ploutus/i/receptor_i.h>
#include <mutex>
#include <string>
#include <set>
#include <cassert>

using namespace ploutus::i;
using namespace amqp;
using namespace std;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;

class md_server_t::server_imp_t
{
private:
    class fanout_t final: public receptor_i
    {
    public:
        fanout_t(
            const string & host,
            const int & port,
            const string & user,
            const string & password)
            : channel_(host, port, user, password)
        {
        }
        virtual void recv(const ploutus::protobuf::msg_t & rsp) override
        {
            assert(rsp.type == ploutus::protobuf::msg_t::PUB_MKT);
            const market_data_t & md = *static_cast<const market_data_t *>(rsp.buf);
            string data;
            md.SerializeToString(&data);
            unique_lock<mutex> lock(mutex_);
            channel_.produce(
                channel_t::AMQ_TOPIC,
                md.contract().c_str(),
                msg_t(msg_t::body_t(data.c_str(), data.size())));
        }
    private:
        channel_t channel_;
        mutex mutex_;
    };
    class subscriber_t final: public channel_t::consumer_i
    {
    public:
        subscriber_t(
            shared_ptr<sender_i> exchange,
            shared_ptr<fanout_t> fanout) :exchange_(exchange), fanout_(fanout)
        {
            assert(fanout);
        }
        virtual void consume(const msg_t & msg) override
        {
            const void * content = nullptr;
            size_t length = 0;
            msg.get_body().get(content, length);
            assert(content);
            assert(length);

            auto instr = string(static_cast<const char*>(content), length);
            if (fanout_instrs_.find(instr) != fanout_instrs_.end())
            {
                return;
            }

            fanout_instrs_.insert(instr);

            subscription_t subscription;
            subscription.set_name(instr);
            ploutus::protobuf::msg_t req
                = { ploutus::protobuf::msg_t::SUB_MKT, &subscription};
            exchange_->send(req, fanout_);
        }
    private:
        set<string> fanout_instrs_;
        shared_ptr<sender_i> exchange_;
        shared_ptr<fanout_t> fanout_;
    };
public:
	server_imp_t(
        const string & host,
        const int & port,
        const string & user,
        const string & password,
        shared_ptr<sender_i> exchange)
        : channel_(host, port, user, password),
        exchange_(exchange)
	{
        shared_ptr<fanout_t> fanout(new fanout_t(host, port, user, password));
        shared_ptr<subscriber_t> subscriber(new subscriber_t(exchange, fanout));
        channel_.add_consumer(channel_t::AMQ_DIRECT, "", subscriber);
	}
    void send(ploutus::protobuf::msg_t & req, shared_ptr<receptor_i> recptor)
    {
        exchange_->send(req, recptor);
    }
private:
    channel_t channel_;
    shared_ptr<sender_i> exchange_;
};

void md_server_t::send(ploutus::protobuf::msg_t & req, shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_server_t::md_server_t(
    const string & host,
    const int & port,
    const string & user,
    const string & password,
    shared_ptr<sender_i> exchange):
	impl_(new server_imp_t(
        host, port, user, password, exchange))
{
}

md_server_t::~md_server_t()
{
}
