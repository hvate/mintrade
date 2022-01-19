/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#include "md_server_t.h"
#include "channel_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include <ploutus/i/receptor_i.h>
#include <mutex>
#include <string>
#include <vector>
#include <set>
#include <cassert>

using namespace ploutus::i;
using namespace zmq;
using namespace std;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::log::logger_t;
using proto_msg_t = ploutus::protobuf::msg_t;

class md_server_t::server_imp_t
{
private:
    class fanout_t final: public receptor_i
    {
    public:
        fanout_t(const string & pub_addr)
         : publisher_(pub_addr, channel_t::PUBLISHER, true)
        {
        }

        virtual void recv(const proto_msg_t & rsp) override
        {
            unique_lock<mutex> lock(mutex_);
            string data;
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
                    assert(false);
                    break;
            }
        }

    private:
        channel_t publisher_;
        mutex mutex_;
    };

    class puller_t final: public channel_t
    {
    public:
        puller_t(
                const std::string & svr_addr,
                const std::string & pub_addr,
                shared_ptr<sender_i> exchange)
        : channel_t(svr_addr, channel_t::PULLER, true),
          fanout_(new fanout_t(pub_addr)),
          exchange_(exchange)
        {
        }

        ~puller_t()
        {
            term();
        }

        virtual void on_recv(const msg_t &msg, const void * buf, size_t len) final
        {
            assert(msg == msg_t::SUBSCRIBE_REQ);
            assert(buf);
            assert(len);

            auto instr = string(static_cast<const char*>(buf), len);
            if (fanout_instrs_.find(instr) != fanout_instrs_.end())
            {
                return;
            }

            fanout_instrs_.insert(instr);
            subscription_t subscription;
            subscription.set_name(instr);
            proto_msg_t req = { proto_msg_t::SUB_MKT, &subscription};
            exchange_->send(req, fanout_);
        }

    private:
        set<string> fanout_instrs_;
        shared_ptr<fanout_t> fanout_;
        shared_ptr<sender_i> exchange_;
    };

public:
	server_imp_t(
            const std::string & svr_addr,
            const std::string & pub_addr,
            std::shared_ptr<ploutus::i::sender_i> exchange)
        : puller_(svr_addr, pub_addr, exchange)
	{
	}

private:
    puller_t puller_;
};

md_server_t::md_server_t(
        const std::string & svr_addr,
        const std::string & pub_addr,
        shared_ptr<sender_i> exchange):
	impl_(new server_imp_t(
                svr_addr,
                pub_addr,
                exchange))
{
}

md_server_t::md_server_t(
        const std::string & addr,
        shared_ptr<sender_i> exchange):
    md_server_t(addr, addr, exchange)
{
}

md_server_t::~md_server_t()
{
}
