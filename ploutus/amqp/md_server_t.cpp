/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_server_t.h"
#include "channel_t.h"
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>
#include <ploutus/i/receptor_i.h>

#include <set>
#include <mutex>
#include <string>
#include <cassert>

using namespace amqp;
using namespace ploutus::i;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;

class md_server_t::server_imp_t
{
private:
    class fanout_t final: public receptor_i
    {
    public:
        fanout_t(const std::string& host, const int& port, const std::string& user, const std::string& password)
            : channel_(host, port, user, password)
        {
        }

        virtual void recv(const ploutus::protobuf::msg_t & rsp) override
        {
            assert(rsp.type == ploutus::protobuf::msg_t::PUB_MKT);
            const market_data_t & md = *static_cast<const market_data_t *>(rsp.buf);
            std::string data;
            md.SerializeToString(&data);
            std::unique_lock<std::mutex> lock(mutex_);
            channel_.produce(channel_t::AMQ_TOPIC, md.contract().c_str(), msg_t(msg_t::body_t(data.c_str(), data.size())));
        }

    private:
        channel_t channel_;
        std::mutex mutex_;
    };

    class subscriber_t final: public channel_t::consumer_i
    {
    public:
        subscriber_t(std::shared_ptr<sender_i> exchange, std::shared_ptr<fanout_t> fanout) :exchange_(exchange), fanout_(fanout)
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

            auto instr = std::string(static_cast<const char*>(content), length);
            if (fanout_instrs_.find(instr) != fanout_instrs_.end())
            {
                return;
            }

            fanout_instrs_.insert(instr);
            subscription_t subscription;
            subscription.set_name(instr);
            ploutus::protobuf::msg_t req = { ploutus::protobuf::msg_t::SUB_MKT, &subscription};
            exchange_->send(req, fanout_);
        }

    private:
        std::set<std::string> fanout_instrs_;
        std::shared_ptr<sender_i> exchange_;
        std::shared_ptr<fanout_t> fanout_;
    };

public:
	server_imp_t(const std::string& host, const int& port, const std::string& user, const std::string& password, std::shared_ptr<sender_i> exchange)
        : channel_(host, port, user, password),
          exchange_(exchange)
	{
        std::shared_ptr<fanout_t> fanout(new fanout_t(host, port, user, password));
        std::shared_ptr<subscriber_t> subscriber(new subscriber_t(exchange, fanout));
        channel_.add_consumer(channel_t::AMQ_DIRECT, "", subscriber);
	}

    void send(ploutus::protobuf::msg_t& req, std::shared_ptr<receptor_i> recptor)
    {
        exchange_->send(req, recptor);
    }

private:
    channel_t channel_;
    std::shared_ptr<sender_i> exchange_;
};

void md_server_t::send(ploutus::protobuf::msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_server_t::md_server_t(const std::string& host, const int& port, const std::string& user, const std::string& password, std::shared_ptr<sender_i> exchange)
    : impl_(new server_imp_t(host, port, user, password, exchange))
{
}

md_server_t::~md_server_t()
{
}
