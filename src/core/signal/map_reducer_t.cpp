/*
 * 2026 Hvate
 * All rights reserved.
 *
 * map_reducer_t 实现 — inline_dispatcher_t 单线程分发，parallel_dispatcher_t 用 lf_thread_pool 并行回调各 receptor。
 *
 * 订阅者表是写时复制的快照：add/del 在 state 锁里换一份新表，分发时在 state 锁里拿走当前表的引用，
 * 放锁后按这份表回调。回调里订阅者抛的异常只记日志，batcher 的 start/stop 始终配对。
 */

#include "map_reducer_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/lf_thread_pool.h"

#include <map>
#include <mutex>
#include <vector>
#include <condition_variable>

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
    // 一次并行分发的完成计数：每个任务做完（包括订阅者抛异常）都 count_down 一次
    class dispatch_latch_t
    {
        public:
            explicit dispatch_latch_t(size_t count)
              : pending_(count)
            {
            }

            void count_down()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (--pending_ == 0) done_.notify_all();
            }

            void wait()
            {
                std::unique_lock<std::mutex> lock(mutex_);
                done_.wait(lock, [this] { return pending_ == 0; });
            }

        private:
            std::mutex mutex_;
            std::condition_variable done_;
            size_t pending_;  // 还没做完的任务数
    };

    typedef std::tuple<const market_data_t*, std::shared_ptr<receptor_i>, dispatch_latch_t*> market_dispatch_task_t;
    typedef ploutus::utils::lf_thread_pool<market_dispatch_task_t> market_dispatch_pool_t;

    // 回调订阅者；抛异常只记日志，不打断这一批的其余订阅者
    template <typename func_t>
    void guarded(const std::string& contract, const char* what, func_t&& func)
    {
        try
        {
            func();
        }
        catch (const std::exception& e)
        {
            PLOUTUS_LOGE("{} contract {} {} threw: {}", k_log_tag, contract, what, e.what());
        }
        catch (...)
        {
            PLOUTUS_LOGE("{} contract {} {} threw unknown exception", k_log_tag, contract, what);
        }
    }

    void deliver_pub(const std::string& contract, const market_data_t& market_data, const std::shared_ptr<receptor_i>& rcv)
    {
        msg_t pub = { msg_t::PUB_MKT, const_cast<market_data_t*>(&market_data) };
        guarded(contract, "PUB_MKT receptor", [&] { rcv->recv(pub); });
    }
} // namespace

class map_reducer_t::inline_dispatcher_t
{
    public:
        explicit inline_dispatcher_t(const std::string& contract)
          : contract_(contract), subscribers_(std::make_shared<subscribers_t>())
        {
        }

        virtual ~inline_dispatcher_t()
        {
        }

        const std::string& contract() const
        {
            return contract_;
        }

        void recv(const msg_t& msg)
        {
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
                    PLOUTUS_LOGW("{} contract {} recv unexpected msg type {}", k_log_tag, contract_, static_cast<int>(msg.type));
                    break;
            }
        }

        ack_state_t add(const std::shared_ptr<receptor_i>& rcv, const std::shared_ptr<batcher_i>& batcher)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            // 关停后不登记也不回 ACK（Ss 关停在前，正常走不到这里）
            if (shut_down_) return ack_state_t::kPending;

            if (state_ == kErred) return ack_state_t::kRejected;

            bool registered = false;
            const auto range = rcv2batcher_.equal_range(rcv);
            for (auto it = range.first; it != range.second; ++it)
            {
                registered = registered || it->second == batcher;
            }

            if (!registered)
            {
                rcv2batcher_.emplace(rcv, batcher);
                rebuild_subscribers();
            }
            return state_ == kReady ? ack_state_t::kAccepted : ack_state_t::kPending;
        }

        void del(const std::set<std::shared_ptr<receptor_i>>& rcvs, const std::set<std::shared_ptr<batcher_i>>& batchers)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const size_t original_size = rcv2batcher_.size();
            for (auto it = rcv2batcher_.begin(); it != rcv2batcher_.end();)
            {
                if (rcvs.count(it->first) != 0 || batchers.count(it->second) != 0)
                {
                    it = rcv2batcher_.erase(it);
                    continue;
                }
                ++it;
            }

            if (rcv2batcher_.size() != original_size) rebuild_subscribers();
        }

        bool empty()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return rcv2batcher_.empty();
        }

        bool erred()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return state_ == kErred;
        }

        // 之后不再分发行情、不再接新订阅；并行分发的线程池在这里 join（等正在进行的那次分发做完）
        void shutdown()
        {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (shut_down_) return;
                shut_down_ = true;
            }

            std::lock_guard<std::recursive_mutex> serial(dispatch_mutex_);
            stop_workers();
        }

    protected:
        // 一次分发的订阅者表；建好后只读，分发线程拿着引用放锁回调。
        struct subscribers_t
        {
            std::vector<std::shared_ptr<receptor_i>> rcvs;     // 去重后的 calc
            std::vector<std::shared_ptr<batcher_i>> batchers;  // 去重后的 batcher
        };

        // 把这条 tick 交给每个订阅者，全部做完才返回
        virtual void dispatch(const market_data_t& market_data, const std::vector<std::shared_ptr<receptor_i>>& rcvs)
        {
            for (const auto& rcv : rcvs)
            {
                deliver_pub(contract_, market_data, rcv);
            }
        }

        virtual void stop_workers()
        {
        }

        const std::string contract_;

    private:
        // 持 mutex_ 调：按 rcv2batcher_ 重建去重后的订阅者表
        void rebuild_subscribers()
        {
            std::set<std::shared_ptr<receptor_i>> rcvs;
            std::set<std::shared_ptr<batcher_i>> batchers;
            for (const auto& item : rcv2batcher_)
            {
                rcvs.insert(item.first);
                batchers.insert(item.second);
            }

            auto subscribers = std::make_shared<subscribers_t>();
            subscribers->rcvs.assign(rcvs.begin(), rcvs.end());
            subscribers->batchers.assign(batchers.begin(), batchers.end());
            subscribers_ = std::move(subscribers);
        }

        // 拿当前订阅者表；关停后返回空
        std::shared_ptr<const subscribers_t> current_subscribers()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (shut_down_) return nullptr;
            return subscribers_;
        }

        void handle_result(const subscription_result_t& result)
        {
            std::lock_guard<std::recursive_mutex> serial(dispatch_mutex_);
            std::shared_ptr<const subscribers_t> subscribers;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (shut_down_ || state_ == kReady) return;
                state_ = result.is_accept() ? kReady : kErred;
                subscribers = subscribers_;
            }

            PLOUTUS_LOGI("{} contract {} ACK_MKT accept={} calcs={}", k_log_tag, contract_, result.is_accept(), subscribers->rcvs.size());
            msg_t ack = { msg_t::ACK_MKT, const_cast<subscription_result_t*>(&result) };
            for (const auto& rcv : subscribers->rcvs)
            {
                guarded(contract_, "ACK_MKT receptor", [&] { rcv->recv(ack); });
            }
        }

        void handle_data(const market_data_t& market_data)
        {
            std::lock_guard<std::recursive_mutex> serial(dispatch_mutex_);
            const auto subscribers = current_subscribers();
            if (!subscribers || subscribers->rcvs.empty()) return;

            for (const auto& batcher : subscribers->batchers)
            {
                guarded(contract_, "batcher start", [&] { batcher->start(); });
            }

            dispatch(market_data, subscribers->rcvs);

            for (const auto& batcher : subscribers->batchers)
            {
                guarded(contract_, "batcher stop", [&] { batcher->stop(); });
            }
        }

    private:
        enum
        {
            kNoAck,
            kReady,
            kErred
        } state_ = kNoAck;                                                                    // md 对 SUB_MKT 的结论；持 mutex_ 读写

        std::mutex mutex_;                                                                    // state 锁：只护下面的账本，持锁不回调
        std::recursive_mutex dispatch_mutex_;                                                 // 串行化分发与线程池增减；add/del 不拿
        bool shut_down_ = false;                                                              // 持 mutex_ 读写
        std::multimap<std::shared_ptr<receptor_i>, std::shared_ptr<batcher_i>> rcv2batcher_;  // 账本：calc → batcher
        std::shared_ptr<const subscribers_t> subscribers_;                                    // 由 rcv2batcher_ 生成的只读快照
};

class map_reducer_t::parallel_dispatcher_t final : public map_reducer_t::inline_dispatcher_t, private market_dispatch_pool_t
{
    public:
        explicit parallel_dispatcher_t(const std::string& contract)
          : inline_dispatcher_t(contract), max_threads_(std::max(1u, std::thread::hardware_concurrency()))
        {
        }

        virtual ~parallel_dispatcher_t() override
        {
            market_dispatch_pool_t::kill_all();
        }

    private:
        // 持 dispatch 锁调：线程数随订阅者数增长到 max_threads_，不收缩（节点空了会整个销毁）
        virtual void dispatch(const market_data_t& market_data, const std::vector<std::shared_ptr<receptor_i>>& rcvs) override
        {
            const size_t wanted = std::min(rcvs.size(), max_threads_);
            for (; workers_ < wanted; ++workers_)
            {
                market_dispatch_pool_t::spawn();
            }

            dispatch_latch_t latch(rcvs.size());
            for (const auto& rcv : rcvs)
            {
                market_dispatch_pool_t::notify_task(market_dispatch_task_t{ &market_data, rcv, &latch });
            }
            latch.wait();
        }

        virtual void stop_workers() override
        {
            market_dispatch_pool_t::kill_all();
            workers_ = 0;
        }

        virtual void handle_task(market_dispatch_task_t task) override
        {
            deliver_pub(contract_, *std::get<0>(task), std::get<1>(task));
            std::get<2>(task)->count_down();
        }

    private:
        const size_t max_threads_;  // 线程数上限：硬件线程数
        size_t workers_ = 0;        // 已起的线程数；持 dispatch 锁读写
};

map_reducer_t::map_reducer_t(const std::string& contract, bool multi_thread)
  : dispatcher_(multi_thread ? new parallel_dispatcher_t(contract) : new inline_dispatcher_t(contract))
{
}

map_reducer_t::~map_reducer_t(void)
{
}

const std::string& map_reducer_t::contract() const
{
    return dispatcher_->contract();
}

ack_state_t map_reducer_t::add(const std::shared_ptr<receptor_i>& rcv, const std::shared_ptr<batcher_i>& batcher)
{
    return dispatcher_->add(rcv, batcher);
}

void map_reducer_t::del(const std::set<std::shared_ptr<receptor_i>>& rcvs, const std::set<std::shared_ptr<batcher_i>>& batchers)
{
    dispatcher_->del(rcvs, batchers);
}

bool map_reducer_t::empty()
{
    return dispatcher_->empty();
}

bool map_reducer_t::erred()
{
    return dispatcher_->erred();
}

void map_reducer_t::shutdown()
{
    dispatcher_->shutdown();
}

void map_reducer_t::recv(const protobuf::msg_t& msg)
{
    dispatcher_->recv(msg);
}

void map_reducer_t::subscribe(const std::shared_ptr<sender_i>& md)
{
    subscription_t sub_mkt;
    sub_mkt.set_name(contract());
    msg_t msg = { protobuf::msg_t::SUB_MKT, &sub_mkt };
    PLOUTUS_LOGI("{} subscribe contract {}", k_log_tag, contract());
    md->send(msg, shared_from_this());
}

std::shared_ptr<map_reducer_t> map_reducer_t::new_map_reducer(const std::string& contract, bool multi_thread)
{
    return std::shared_ptr<map_reducer_t>(new map_reducer_t(contract, multi_thread));
}
