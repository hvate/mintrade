/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */

#include "md_replayer_t.h"
#include "../os/fstream.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include <boost/endian/conversion.hpp>
#include <iostream>

using namespace ploutus::exchange;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::i::receptor_i;
using ploutus::os::ifstream;

using boost::filesystem::path;
using boost::endian::little_to_native_inplace;
using std::shared_ptr;
using std::string;
using std::vector;
using std::cout;
using std::endl;
using std::set;
using std::make_pair;

md_replayer_t::md_replayer_t(const vector<path> & files):
    files_(files),
    file_index_(0)
{
}

md_replayer_t::~md_replayer_t()
{
}

void md_replayer_t::send(msg_t & msg, shared_ptr<receptor_i> receptor)
{
    assert(msg.type == msg_t::SUB_MKT || msg.type == msg_t::UNS_MKT);

    if (msg.type == msg_t::SUB_MKT)
    {
        const subscription_t & subscription = *static_cast<const subscription_t*>(msg.buf);
        subs_.push(make_pair(subscription, receptor));
    }
    else if (msg.type == msg_t::UNS_MKT)
    {
        unsubs_.push(receptor);
    }
}

void md_replayer_t::process_subs()
{
    while(subs_.size())
    {
        auto & pair = subs_.front();
        auto & subscription = pair.first;
        auto & receptor = pair.second;
        
        subscription_result_t result;
        result.set_is_accept(true);
        result.set_name(subscription.name());
        msg_t ack = {msg_t::ACK_MKT, &result};
        receptor->recv(ack);
        register_receptor(subscription.name(), receptor);
        subs_.pop();
    }
    while(unsubs_.size())
    {
        auto & receptor = unsubs_.front();
        set<string> unused_contracts;
        unregister_receptor(receptor, unused_contracts);
        unsubscription_result_t result;
        result.set_is_complete(true);
        msg_t ack = {msg_t::AKU_MKT, &result};
        receptor->recv(ack);
        unsubs_.pop();
    }
}

shared_ptr<ifstream> md_replayer_t::cur_ifs()
{
    if(!ifs_)
    {
        if(file_index_ < files_.size())
        {
            ifs_.reset(new ifstream(
                        files_[file_index_++].string(),
                        ifstream::binary));
        }
    }
    return ifs_;
}

void md_replayer_t::nxt_ifs()
{
    ifs_.reset();
}

size_t md_replayer_t::process_marketdata(size_t steps)
{
    uint32_t size = 0;
    market_data_t md;
    string data;
    size_t done = 0;
    while (auto ifs = cur_ifs())
    {
        while(ifs->read((char*)&size, sizeof(size)))
        {
            little_to_native_inplace(size);
            data.resize(size);
            ifs->read(&data[0], size);
            md.ParseFromString(data);
            for (auto receptor : find_receptors(md.contract()))
            {
                msg_t msg = { msg_t::PUB_MKT, &md };
                receptor->recv(msg);
            }
            if (++done >= steps && steps > 0)
            {
                return done;
            }

            if (empty())
            {
                return done;
            }
            
        }
        nxt_ifs();
    }
    return done;
}

size_t md_replayer_t::run(size_t steps)
{
    process_subs();
    return process_marketdata(steps);
}
