/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#include "map_reducer_t.h"

#include "../utils/lf_thread_pool.h"
#include "../log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include <map>
#include <set>
#include <vector>
#include <string>
#include <mutex>
#include <future>
#include <tuple>

using namespace ploutus::signal;
using ploutus::log::logger_t;
using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::msg_t;

using std::unique_lock;
using std::mutex;
using std::recursive_mutex;
using std::set;
using std::shared_ptr;
using std::promise;

static const char * const _LOG = "[SignalMapReducer]";

namespace
{
    typedef 
        std::tuple<
                  const market_data_t *,
                  shared_ptr<receptor_i>,
                  shared_ptr<promise<void>>> _context_t;
    typedef ploutus::utils::lf_thread_pool<_context_t> _thread_pool_t;
}

class map_reducer_t::impl_t
{
    public:
        impl_t(const std::string & contract):
            state_(kNoAck),
            contract_(contract)
        {
        }

        virtual ~impl_t()
        {
        }

        void recv(const msg_t & msg)
        {
            unique_lock<recursive_mutex> lock(mutex_);
            switch (msg.type)
            {
                case msg_t::ACK_MKT:
                    handle_result(
                            *reinterpret_cast<const subscription_result_t*>(msg.buf));
                    return;
                case msg_t::PUB_MKT:
                    handle_data(
                            *reinterpret_cast<const market_data_t*>(msg.buf));
                    return;
                case msg_t::AKU_MKT:
                    return;
                default:
                    logger_t::warn("recv unexpected type msg {}", _LOG);
                    return;
            }
        }

        void add(
                const shared_ptr<receptor_i> & rcv,
                const shared_ptr<batcher_i> & batcher)
        {
            unique_lock<recursive_mutex> lock(mutex_);
            if (state_ != kNoAck)
            {
                subscription_result_t result;
                result.set_name(contract_);
                result.set_is_accept(state_ == kReady);
                msg_t ack = {msg_t::ACK_MKT, &result};
                rcv->recv(ack);
                if (state_ != kReady)
                {
                    return;
                }
            }
            auto original_size = rcvs_.size();
            rcvs_.insert(rcv);
            if (rcvs_.size() > original_size)
            {
                more_rcv();
            }
            batchers_.insert(batcher);
            rcv2batcher_.insert(make_pair(rcv, batcher));
        }

        void del(const set<shared_ptr<receptor_i>> & rcvs)
        {
            unique_lock<recursive_mutex> lock(mutex_);
            auto original_size = rcvs_.size();
            rcvs_.clear();
            batchers_.clear();
            for (auto it = rcv2batcher_.begin(); it != rcv2batcher_.end();)
            {
                if (rcvs.find(it->first) != rcvs.end())
                {
                    it = rcv2batcher_.erase(it);
                    continue;
                }
                rcvs_.insert(it->first);
                batchers_.insert(it->second);
                ++it;
            }
            for (size_t i =0; i < (original_size - rcvs_.size()); ++i)
            {
                less_rcv();
            }
        }

        bool empty()
        {
            return (state_ != kNoAck) && rcvs_.empty();
        }
    private:
        virtual void more_rcv()
        {
        }

        virtual void less_rcv()
        {
        }

        void handle_result(const subscription_result_t & result)
        {
            if (state_ == kReady)
            {
                return;
            }
            state_ = kReady;
            if (!result.is_accept())
            {
                state_ = kErred;
            }
            for (auto & rcv : rcvs_)
            {
                msg_t ack = {msg_t::ACK_MKT, const_cast<subscription_result_t*>(&result)};
                rcv->recv(ack);
            }
        }

        void handle_data(const market_data_t &market_data)
        {
            beg_batch();
            reduce(map(market_data));
            end_batch();
        }

        void beg_batch()
        {
            for (auto & batcher : batchers_)
            {
                batcher->start();
            }
        }

        virtual void each_map(
                const market_data_t & market_data,
                const shared_ptr<receptor_i> & rcv,
                size_t index)
        {
            msg_t pub = {
                msg_t::PUB_MKT,
                const_cast<market_data_t*>(&market_data)};
            rcv->recv(pub);
        }

        size_t map(const market_data_t & market_data)
        {
            size_t index = 0;
            for (auto & rcv : rcvs_)
            {
                each_map(market_data, rcv, index++);
            }
            return index;
        }

        virtual void each_reduce(size_t)
        {
        }

        void reduce(size_t size)
        {
            for (size_t i = 0; i < size; ++i)
            {
                each_reduce(i);
            }
        }

        void end_batch()
        {
            for (auto & batcher : batchers_)
            {
                batcher->stop();
            }
        }

    private:
        enum
        {
            kNoAck,
            kReady,
            kErred
        } state_;
        std::string contract_;
        std::recursive_mutex mutex_;
        std::set<std::shared_ptr<receptor_i>> rcvs_;
        std::multimap<std::shared_ptr<receptor_i>, std::shared_ptr<batcher_i>> rcv2batcher_;
        std::set<std::shared_ptr<batcher_i>> batchers_;
};

class map_reducer_t::mimpl_t final:
    public map_reducer_t::impl_t,
    private _thread_pool_t
{
    public:
        mimpl_t(const std::string & contract):
            impl_t(contract),
            max_threads_(std::thread::hardware_concurrency())
        {
        }

        virtual ~mimpl_t() override
        {
            _thread_pool_t::kill_all();
        }
    private:
        virtual void more_rcv()
        {
            if (promises_.size() < max_threads_)
            {
                _thread_pool_t::spawn();
            }
            promises_.push_back(shared_ptr<promise<void>>(new promise<void>));
        }

        virtual void less_rcv()
        {
            promises_.pop_back();
            if (promises_.size() < max_threads_)
            {
                _thread_pool_t::kill();
            }
        }

        virtual void each_map(
                const market_data_t & market_data,
                const shared_ptr<receptor_i> & rcv,
                size_t index) override
        {
            *promises_[index] = promise<void>();
            _context_t context{&market_data, rcv, promises_[index++]};
            _thread_pool_t::notify_task(context);
        }

        virtual void handle_task(_context_t context) override
        {
            auto market_data = std::get<0>(context);
            auto rcv = std::get<1>(context);
            auto p = std::get<2>(context);
            msg_t pub = {
                msg_t::PUB_MKT,
                const_cast<market_data_t*>(market_data)};
            rcv->recv(pub);
            p->set_value();
        }

        virtual void each_reduce(size_t index) override
        {
            auto f = promises_[index]->get_future();
            f.wait();
        }

    private:
        std::vector<std::shared_ptr<std::promise<void>>> promises_;
        const size_t max_threads_;
};

map_reducer_t::map_reducer_t(
        const std::string & contract,
        bool multithread):
    impl_(multithread ? new mimpl_t(contract) : new impl_t(contract))
{
}
map_reducer_t::~map_reducer_t(void)
{
}

void map_reducer_t::add(
        const shared_ptr<receptor_i> & rcv,
        const shared_ptr<batcher_i> & batcher)
{
    impl_->add(rcv, batcher);
}

void map_reducer_t::del(
        const set<shared_ptr<receptor_i>> & rcvs)
{
    impl_->del(rcvs);
}

bool map_reducer_t::empty()
{
    return impl_->empty();
}

void map_reducer_t::recv(const protobuf::msg_t & msg)
{
    impl_->recv(msg);
}

shared_ptr<map_reducer_t> map_reducer_t::new_map_reducer(
        const std::string & contract,
        const shared_ptr<sender_i> & md,
        bool multithread)
{
    auto map_reducer
        = shared_ptr<map_reducer_t>(
                new map_reducer_t(contract, multithread));
    subscription_t sub_mkt;
    sub_mkt.set_name(contract);
    msg_t msg = {protobuf::msg_t::SUB_MKT, &sub_mkt};
    logger_t::info("{} subscribe contract {}", _LOG, contract);
    md->send(msg, map_reducer);
    return map_reducer;
}

