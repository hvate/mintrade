/*
 * 2026 Hvate
 * All rights reserved.
 *
 * calc_t 实现 — 单因子 calc 节点：PUB_MKT 驱动 algorithm::process，就绪后 PUB_SIG。
 *
 * 链路：Ss 注册 calc → ACK_MKT 订阅合约 → PUB_MKT → handle_data
 *   → algorithm::process/add → is_ready → get_val → 构造 signal_t → 下游 recv。
 * 有 dep 的因子要 port 与 dep 两个合约的 ACK_MKT 都到齐（kSrcReady | kDepReady）才回 ACK_SIG、发 PUB_SIG。
 */

#include "calc_t.h"
#include "algorithm/bv_t.h"
#include "algorithm_factory_t.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <vector>
#include <algorithm>

using namespace ploutus::signal;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_result_t;

using ploutus::i::receptor_i;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::signal::algorithm::algorithm_i;

static const char* const k_log_tag = "[signal_calc]";

class calc_t::imp_t
{
    public:
        explicit imp_t(const std::string& signal_name)
          : state_(kNotReady), signal_(new signal_t), algorithm_(algorithm_factory_t::create(signal_name)),
            port_contract_(symbol_parser_t::get_contract(signal_parser_t::get_port(signal_name)))
        {
            signal_->set_time(0L);
            signal_->set_value(NAN);
            signal_->set_contract("");
            signal_->set_local_time(0L);
            signal_->set_name(signal_name);

            if (signal_parser_t::has_dep(signal_name))
            {
                dep_contract_ = symbol_parser_t::get_contract(signal_parser_t::get_dep(signal_name));
            }
            else
            {
                state_ |= kDepReady;
            }
        }

        void recv(const protobuf::msg_t& msg)
        {
            switch (msg.type)
            {
                case msg_t::PUB_MKT:
                    handle_data(*reinterpret_cast<const market_data_t*>(msg.buf));
                    break;

                case msg_t::ACK_MKT:
                    handle_result(*reinterpret_cast<const subscription_result_t*>(msg.buf));
                    break;

                default:
                    PLOUTUS_LOGW("{} signal {} recv unexpected msg type {}", k_log_tag, signal_->name(), static_cast<int>(msg.type));
                    break;
            }
        }

        ack_state_t add(const std::shared_ptr<receptor_i>& receptor)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (std::find(receptors_.begin(), receptors_.end(), receptor) == receptors_.end()) receptors_.push_back(receptor);

            if (state_ & kError) return ack_state_t::kRejected;

            return state_ == kAllReady ? ack_state_t::kAccepted : ack_state_t::kPending;
        }

        void del(const std::set<std::shared_ptr<receptor_i>>& receptors)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            receptors_.erase(std::remove_if(receptors_.begin(), receptors_.end(),
                [&receptors](const std::shared_ptr<receptor_i>& receptor) { return receptors.count(receptor) != 0; }), receptors_.end());
        }

        bool empty()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return receptors_.empty();
        }

        bool erred()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return (state_ & kError) != 0;
        }

    private:
        // 放锁后调：把 ACK_SIG 交给持锁时拷下来的下游
        void ack_sig(const std::vector<std::shared_ptr<receptor_i>>& receptors, bool is_accept)
        {
            subscription_result_t result;
            result.set_name(signal_->name());
            result.set_is_accept(is_accept);
            msg_t ack = { msg_t::ACK_SIG, &result };
            for (const auto& receptor : receptors)
            {
                receptor->recv(ack);
            }
        }

        // 持 mutex_ 调：下游（merger / cacher）收到 PUB_SIG 只改自己的缓存，不往外调
        void pub_sig()
        {
            msg_t pub = { msg_t::PUB_SIG, signal_.get() };
            for (const auto& receptor : receptors_)
            {
                receptor->recv(pub);
            }
        }

        void handle_result(const subscription_result_t& result)
        {
            std::vector<std::shared_ptr<receptor_i>> receptors;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                // 已就绪或已出错：结论已经交付过，后来的 ACK_MKT 不再改状态
                if (state_ == kAllReady || (state_ & kError)) return;

                if (result.is_accept())
                {
                    // port 与 dep 是同一个合约时，一条 ACK 两边都算就绪
                    state_ |= (result.name() == port_contract_ ? kSrcReady : 0) | (result.name() == dep_contract_ ? kDepReady : 0);
                    if (state_ != kAllReady) return;
                }
                else
                {
                    state_ |= kError;
                    PLOUTUS_LOGW("{} signal {} rejected: md refused contract {}", k_log_tag, signal_->name(), result.name());
                }
                receptors = receptors_;
            }
            ack_sig(receptors, result.is_accept());
        }

        void handle_data(const market_data_t& md)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ & kError)
            {
                // 行情订阅被拒的另一条腿还会来 tick：不算了，只提示一次
                if (!error_logged_)
                {
                    error_logged_ = true;
                    PLOUTUS_LOGW("{} signal {} in error state, ignore mkt data from {}", k_log_tag, signal_->name(), md.contract());
                }
                return;
            }

            algorithm_->process(md);

            // 没就绪说明策略还没收到 ACK_SIG，这时不发 PUB_SIG
            if (algorithm_->is_ready() && state_ == kAllReady)
            {
                signal_->set_contract(md.contract());
                signal_->set_value(algorithm_->get_val());
                signal_->set_time(md.timestamps().exchange());
                signal_->set_local_time(md.timestamps().dataserver());
                pub_sig();
            }
        }

    private:
        enum
        {
            kNotReady = 0x0,
            kSrcReady = 0x1,
            kDepReady = 0x2,
            kAllReady = 0x3,
            kError = 0x4
        };

    private:
        int state_;                                            // kSrcReady / kDepReady / kError 位；持 mutex_ 读写
        bool error_logged_ = false;                            // kError 后的行情只提示一次；持 mutex_ 读写
        std::mutex mutex_;                                     // 护状态、算法与下游表
        std::shared_ptr<signal_t> signal_;                     // PUB_SIG 载荷；name 构造后不变
        std::shared_ptr<algorithm_i> algorithm_;               // 因子算法
        const std::string port_contract_;                      // 因子本合约
        std::string dep_contract_;                             // 依赖合约；无 dep 时为空
        std::vector<std::shared_ptr<receptor_i>> receptors_;   // 下游（merger / cacher），不重复
};

calc_t::calc_t(const std::string& signal_name)
  : imp_(new imp_t(signal_name))
{
}

calc_t::~calc_t()
{
}

void calc_t::recv(const protobuf::msg_t& msg)
{
    imp_->recv(msg);
}

ack_state_t calc_t::add(const std::shared_ptr<receptor_i>& receptor)
{
    return imp_->add(receptor);
}

void calc_t::del(const std::set<std::shared_ptr<receptor_i>>& receptors)
{
    imp_->del(receptors);
}

bool calc_t::empty()
{
    return imp_->empty();
}

bool calc_t::erred()
{
    return imp_->erred();
}

