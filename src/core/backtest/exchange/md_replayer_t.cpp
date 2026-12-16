/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_replayer_t 实现 — 从 journal 文件顺序回放 PUB_MKT，供离线回测/回归。
 *
 * 链路：Ss SUB_MKT → send 入队 subs_ → process_subs ACK_MKT
 *   → register_receptor → replay 循环读二进制 market_data_t 推送 PUB_MKT。
 */

#include "md_replayer_t.h"
#include "ploutus/utils/endian_t.h"

using namespace ploutus::exchange;
using ploutus::os::ifstream;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;

using boost::filesystem::path;
using ploutus::endian::little_to_native_inplace;

md_replayer_t::md_replayer_t(const std::vector<path>& files)
  : files_(files), file_index_(0)
{
}

md_replayer_t::~md_replayer_t()
{
}

// SUB_MKT/UNS_MKT：订阅/退订入队，由 process_subs 批量 ACK 并注册 receptor。
void md_replayer_t::send(msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    assert(msg.type == msg_t::SUB_MKT || msg.type == msg_t::UNS_MKT);
    if (msg.type == msg_t::UNS_MKT)
    {
        unsubs_.push(receptor);
    }
    else if (msg.type == msg_t::SUB_MKT)
    {
        const subscription_t& subscription = *static_cast<const subscription_t*>(msg.buf);
        subs_.push(std::make_pair(subscription, receptor));
    }
}

void md_replayer_t::process_subs()
{
    while(subs_.size())
    {
        auto& pair = subs_.front();
        auto& subscription = pair.first;
        auto& receptor = pair.second;
        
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
        auto& receptor = unsubs_.front();
        std::set<std::string> unused_contracts;
        unregister_receptor(receptor, unused_contracts);

        unsubscription_result_t result;
        result.set_is_complete(true);
        msg_t ack = {msg_t::AKU_MKT, &result};
        receptor->recv(ack);
        unsubs_.pop();
    }
}

std::shared_ptr<std::ifstream> md_replayer_t::cur_ifs()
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
    size_t done = 0;
    market_data_t md;
    std::string data;
    uint32_t size = 0;

    while (auto ifs = cur_ifs())
    {
        while (!shut_down_ && ifs->read((char*)&size, sizeof(size)))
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

            if (++done >= steps && steps > 0) return done;

            if (empty()) return done;
        }

        if (shut_down_) return done;
        nxt_ifs();
    }
    return done;
}

size_t md_replayer_t::run(size_t steps)
{
    std::lock_guard<std::recursive_mutex> lock(run_mutex_);
    if (shut_down_) return 0;

    const auto outer = running_thread_.exchange(std::this_thread::get_id());
    struct restore_t
    {
        std::atomic<std::thread::id>& running;
        std::thread::id previous;
        ~restore_t() { running = previous; }
    } restore{ running_thread_, outer };

    process_subs();
    return process_marketdata(steps);
}

void md_replayer_t::shutdown()
{
    shut_down_ = true;
    if (running_thread_.load() != std::this_thread::get_id())
    {
        // 等别的线程上正在跑的 run 返回
        std::lock_guard<std::recursive_mutex> wait(run_mutex_);
    }
}
