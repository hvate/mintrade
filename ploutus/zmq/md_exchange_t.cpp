/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#include "md_exchange_t.h"
#include "channel_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include <ploutus/utils/lf_thread_pool.h>
#include <ploutus/exchange/md_monitor_t.h>
#include <memory>
#include <set>
#include <string>
#include <cassert>
#include <utility>

using namespace zmq;
using namespace std;
using namespace ploutus::utils;
using namespace ploutus::exchange;
using namespace ploutus::i;

using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using proto_msg_t = ploutus::protobuf::msg_t;
using ploutus::log::logger_t;

namespace
{
    typedef pair<shared_ptr<market_data_t>, shared_ptr<receptor_i>> context_t;
}

class md_exchange_t::exchange_imp_t
{
private:
    class md_subscriber_t final :
        public channel_t,
        public lf_thread_pool<context_t>,
        public md_monitor_t
    {
    private:
        using md_monitor_t::find_receptors;
    public:
        md_subscriber_t(
                const string & sub_addr,
                const size_t & threads):
            channel_t(sub_addr, channel_t::SUBSCRIBER, false)
        {
            filter(msg_t::MARKET_DATA);
            for (size_t i = 0; i < threads; ++i)
            {
                spawn();
            }
        }
        ~md_subscriber_t()
        {
            term();
            kill_all();
        }
        virtual void on_recv(const msg_t &msg, const void *buf, size_t len) final
        {
            assert(msg == msg_t::MARKET_DATA);
            assert(buf);
            shared_ptr<market_data_t> market_data(new market_data_t);
            string str(static_cast<const char *>(buf), len);
            market_data->ParseFromString(str);

            string instr;
            if (market_data->bid_size() > 5)
            {
                instr = market_data->contract() + "." + to_string(static_cast<int>(md_t::L2_SNAPSHOT));
            }
            else if (market_data->has_l2_best_order())
            {
                instr = market_data->contract() + "." + to_string(static_cast<int>(md_t::L2_BEST_ORDER));
            }
            else if (market_data->has_l2_order())
            {
                instr = market_data->contract() + "." + to_string(static_cast<int>(md_t::L2_ORDER));
            }
            else if (market_data->has_l2_trade())
            {
                instr = market_data->contract() + "." + to_string(static_cast<int>(md_t::L2_TRADE));
            }
            else
            {
                instr = market_data->contract() + "." + to_string(static_cast<int>(md_t::L1_SNAPSHOT));
            }

            for (auto receptor: find_receptors(instr))
            {
                notify_task(make_pair(market_data, receptor));
            }
        }
        virtual void handle_task(context_t context) override final
        {
            auto & market_data = context.first;
            auto & receptor = context.second;
            proto_msg_t msg = { proto_msg_t::PUB_MKT, market_data.get() };
            receptor->recv(msg);
        }
    };
public:
    exchange_imp_t(
            const string & sub_addr,
            const string & svr_addr,
            const size_t & threads):
        subscriber_(new md_subscriber_t(sub_addr, threads)),
        pusher_(new channel_t(svr_addr, channel_t::PUSHER, false))

    {
    }
    void send(
        proto_msg_t & req,
        shared_ptr<receptor_i> recptor)
    {
        assert(req.type == proto_msg_t::SUB_MKT);
        const auto & subscription
            = *static_cast<subscription_t*>(req.buf);

        vector<string> instrs;
        encode_instrs(subscription, instrs);
        for (const auto &instr : instrs)
        {
            subscriber_->register_receptor(
                instr,
                recptor);
        }

        auto & instr = subscription.name();
        vector<uint8_t> filvec;
        auto size = instr.size();
        assert(size <= UINT8_MAX);
        filvec.resize(size + 1);
        filvec[0] = size;
        memcpy(&filvec[1], instr.c_str(), size);
        pusher_->send(
                msg_t::SUBSCRIBE_REQ,
                instr.c_str(),
                instr.length());
    }
    ~exchange_imp_t()
    {
    }
private:
    void encode_instrs(const subscription_t &sub, vector<string>& instrs)
    {
        string name = sub.name();
        auto type = sub.data_type();
        if (type == static_cast<int>(md_t::L2_DATA_ALL))
        {
            instrs.push_back(name + "." + to_string(static_cast<int>(md_t::L2_SNAPSHOT)));
            instrs.push_back(name + "." + to_string(static_cast<int>(md_t::L2_BEST_ORDER)));
            instrs.push_back(name + "." + to_string(static_cast<int>(md_t::L2_TRADE)));
            instrs.push_back(name + "." + to_string(static_cast<int>(md_t::L2_ORDER)));
        }
        else
        {
            instrs.push_back(name + "." + to_string(type));
        }
    }
private:
    shared_ptr<md_subscriber_t> subscriber_;
    shared_ptr<channel_t> pusher_;
};

void md_exchange_t::send(proto_msg_t & req, shared_ptr<receptor_i> recptor)
{
    impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(
        const string & sub_addr,
        const string & svr_addr,
        const size_t & threads)
    : impl_(new exchange_imp_t(sub_addr, svr_addr, threads))
{
}
md_exchange_t::md_exchange_t(
        const string & addr,
        const size_t & threads)
    : md_exchange_t(addr, addr, threads)
{
}

md_exchange_t::~md_exchange_t()
{
}
