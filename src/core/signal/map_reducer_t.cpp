/*
 * 2026 Hvate
 * All rights reserved.
 *
 * map_reducer_t 实现 — inline_dispatcher_t 单线程分发，parallel_dispatcher_t 用 lf_thread_pool 并行回调各 receptor。
 */

#include "map_reducer_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/lf_thread_pool.h"

#include <map>
#include <future>

using namespace ploutus::signal;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;

static const char* const k_log_tag = "[signal_map_reducer]";

namespace
{
    typedef std::tuple<const market_data_t*, std::shared_ptr<receptor_i>, std::shared_ptr<std::promise<void>>> market_dispatch_task_t;
    typedef ploutus::utils::lf_thread_pool<market_dispatch_task_t> market_dispatch_pool_t;
} // namespace

class map_reducer_t::inline_dispatcher_t
{
    public:
        explicit inline_dispatcher_t(const std::string& contract)
          : state_(kNoAck), contract_(contract)
        {
        }

        virtual ~inline_dispatcher_t()
        {
        }

        void recv(const msg_t& msg)
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            if (shut_down_)
            {
                return;
            }

            switch (msg.type)
            {
                case msg_t::AKU_MKT:
                    break;

                case msg_t::PUB_MKT:
                    handle_data(*reinterpret_cast<const market_data_t*>(msg.buf));
                    break;

                case msg_t::ACK_MKT:
                    handle_result(*reinterpret_cast<const subscription_result_t*>(msg.buf));
                    break;

                default:
                    PLOUTUS_LOGW("[signal_map_reducer] recv unexpected type msg {}", k_log_tag);
                    break;
            }
        }

        void add(const std::shared_ptr<receptor_i>& rcv, const std::shared_ptr<batcher_i>& batcher)
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            if (shut_down_)
            {
                return;
            }

            if (state_ != kNoAck)
            {
                subscription_result_t result;
                result.set_name(contract_);
                result.set_is_accept(state_ == kReady);
                msg_t ack = { msg_t::ACK_MKT, &result };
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
            rcv2batcher_.insert(std::make_pair(rcv, batcher));
        }

        void del(const std::set<std::shared_ptr<receptor_i>>& rcvs)
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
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

            for (size_t i = 0; i < (original_size - rcvs_.size()); ++i)
            {
                less_rcv();
            }
        }

        bool empty()
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            return rcvs_.empty();
        }

        // 之后不再分发行情、不再接新订阅；并行分发的线程池在这里 join
        void shutdown()
        {
            std::unique_lock<std::recursive_mutex> lock(mutex_);
            if (shut_down_)
            {
                return;
            }
            shut_down_ = true;
            stop_workers();
        }

    private:
        virtual void more_rcv() { }
        virtual void less_rcv() { }
        virtual void stop_workers() { }

        void handle_result(const subscription_result_t& result)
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

            for (auto& rcv : rcvs_)
            {
                subscription_result_t* sub = const_cast<subscription_result_t*>(&result);
                msg_t ack = { msg_t::ACK_MKT, sub };
                rcv->recv(ack);
            }
        }

        void handle_data(const market_data_t& market_data)
        {
            beg_batch();
            reduce(map(market_data));
            end_batch();
        }

        void beg_batch()
        {
            for (auto& batcher : batchers_)
            {
                batcher->start();
            }
        }

        virtual void each_map(const market_data_t& market_data, const std::shared_ptr<receptor_i>& rcv, size_t index)
        {
            market_data_t* md = const_cast<market_data_t*>(&market_data);
            msg_t pub = { msg_t::PUB_MKT, md };
            rcv->recv(pub);
        }

        size_t map(const market_data_t& market_data)
        {
            size_t index = 0;
            for (auto& rcv : rcvs_)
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
            for (auto& batcher : batchers_)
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
        bool shut_down_ = false;     // 持 mutex_ 读写
        std::set<std::shared_ptr<receptor_i>> rcvs_;
        std::set<std::shared_ptr<batcher_i>> batchers_;
        std::multimap<std::shared_ptr<receptor_i>, std::shared_ptr<batcher_i>> rcv2batcher_;
};

class map_reducer_t::parallel_dispatcher_t final : public map_reducer_t::inline_dispatcher_t, private market_dispatch_pool_t
{
    public:
        explicit parallel_dispatcher_t(const std::string& contract)
          : inline_dispatcher_t(contract), max_threads_(std::thread::hardware_concurrency())
        {
        }

        virtual ~parallel_dispatcher_t() override
        {
            market_dispatch_pool_t::kill_all();
        }

    private:
        virtual void more_rcv()
        {
            if (promises_.size() < max_threads_)
            {
                market_dispatch_pool_t::spawn();
            }
            promises_.push_back(std::shared_ptr<std::promise<void>>(new std::promise<void>));
        }

        virtual void less_rcv()
        {
            promises_.pop_back();
            if (promises_.size() < max_threads_)
            {
                market_dispatch_pool_t::kill();
            }
        }

        virtual void stop_workers() override
        {
            market_dispatch_pool_t::kill_all();
        }

        virtual void each_map(const market_data_t& market_data, const std::shared_ptr<receptor_i>& rcv, size_t index) override
        {
            *promises_[index] = std::promise<void>();
            market_dispatch_task_t context{ &market_data, rcv, promises_[index++] };
            market_dispatch_pool_t::notify_task(context);
        }

        virtual void handle_task(market_dispatch_task_t context) override
        {
            auto market_data = std::get<0>(context);
            auto rcv = std::get<1>(context);
            auto p = std::get<2>(context);

            market_data_t* md = const_cast<market_data_t*>(market_data);
            msg_t pub = { msg_t::PUB_MKT, md };
            rcv->recv(pub);
            p->set_value();
        }

        virtual void each_reduce(size_t index) override
        {
            auto f = promises_[index]->get_future();
            f.wait();
        }

    private:
        const size_t max_threads_;
        std::vector<std::shared_ptr<std::promise<void>>> promises_;
};

map_reducer_t::map_reducer_t(const std::string& contract, bool multi_thread)
  : dispatcher_(multi_thread ? new parallel_dispatcher_t(contract) : new inline_dispatcher_t(contract))
{
}

map_reducer_t::~map_reducer_t(void)
{
}

void map_reducer_t::add(const std::shared_ptr<receptor_i>& rcv, const std::shared_ptr<batcher_i>& batcher)
{
    dispatcher_->add(rcv, batcher);
}

void map_reducer_t::del(const std::set<std::shared_ptr<receptor_i>>& rcvs)
{
    dispatcher_->del(rcvs);
}

bool map_reducer_t::empty()
{
    return dispatcher_->empty();
}

void map_reducer_t::shutdown()
{
    dispatcher_->shutdown();
}

void map_reducer_t::recv(const protobuf::msg_t& msg)
{
    dispatcher_->recv(msg);
}

std::shared_ptr<map_reducer_t> map_reducer_t::new_map_reducer(const std::string& contract, const std::shared_ptr<sender_i>& md, bool multi_thread)
{
    auto map_reducer = std::shared_ptr<map_reducer_t>(new map_reducer_t(contract, multi_thread));
    subscription_t sub_mkt;
    sub_mkt.set_name(contract);

    msg_t msg = { protobuf::msg_t::SUB_MKT, &sub_mkt };
    PLOUTUS_LOGI("{} subscribe contract {}", k_log_tag, contract);
    md->send(msg, map_reducer);
    return map_reducer;
}

