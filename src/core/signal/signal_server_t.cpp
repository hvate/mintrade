/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_server_t（Ss）实现 — 行情/信号订阅路由与 calc_t 因子计算调度。
 *
 * 在整条 Signal 链路中的位置：
 *   策略 SUB_SYM → 本类 send(SUB_SYM) → Md SUB_MKT / cacher 本地缓存
 *   Md PUB_MKT → cacher/map_reducer → calc_t::recv → algorithm → PUB_SIG
 *   策略 SUB_SIG → 注册 calc receptor → ACK_SIG / PUB_SIG 回传。
 *
 * multi_thread_=true 时 calc 在独立线程；is_local 订阅走 mcacher 合并同合约 tick。
 */

#include "cacher_t.h"
#include "signal_server_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/signal_parser_t.h"

#include <vector>

using namespace ploutus::signal;

using ploutus::i::receptor_i;
using ploutus::signal::calc_t;
using ploutus::protobuf::msg_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::signal_parser_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::unsubscription_result_t;

static const char* const k_log_tag = "[signal_server]";

signal_server_t::signal_server_t(std::shared_ptr<i::sender_i> md, bool multi_thread)
  : multi_thread_(multi_thread), md_(md)
{
}

std::shared_ptr<signal_server_t> signal_server_t::new_signal_server(std::shared_ptr<i::sender_i> md, bool multi_thread)
{
    return std::shared_ptr<signal_server_t> (new signal_server_t(md, multi_thread));
}

signal_server_t::~signal_server_t()
{
}

void signal_server_t::shutdown()
{
    std::vector<std::shared_ptr<map_reducer_t>> reducers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shut_down_)
        {
            return;
        }
        shut_down_ = true;
        for (const auto& item : contract2mapreducer_)
        {
            reducers.push_back(item.second);
        }
    }

    for (const auto& reducer : reducers)
    {
        reducer->shutdown();
    }
    PLOUTUS_LOGI("{} shutdown map_reducers={}", k_log_tag, reducers.size());
}

/** SUB_SYM/SUB_SIG/UNS_* 入口：symbol 校验、转发 Md 或创建 calc_t/cacher。 */
void signal_server_t::send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shut_down_)
        {
            PLOUTUS_LOGW("{} request ignored after shutdown type={}", k_log_tag, static_cast<int>(msg.type));
            return;
        }
    }

    if (msg.type == protobuf::msg_t::SUB_SYM)
    {
        auto& sub_mkt = *static_cast<subscription_t*>(msg.buf);
        PLOUTUS_LOGI("{} subscribe mkt data symbol {}", k_log_tag, sub_mkt.name());

        if (!symbol_parser_t::has_contract(sub_mkt.name()))
        {
            if (!sub_mkt.is_local())
            {
                subscription_result_t result;
                result.set_name(sub_mkt.name());
                result.set_is_accept(false);
                msg_t ack = { protobuf::msg_t::ACK_MKT, &result };
                receptor->recv(ack);
            }
            else
            {
                ploutus::types::market_data_t md;
                md.is_accept = false;
                md.contract = sub_mkt.name();
                msg_t ack = { protobuf::msg_t::ACK_MKT, &md };
                receptor->recv(ack);
            }
            return;
        }

        auto contract = symbol_parser_t::get_contract(sub_mkt.name());
        sub_mkt.set_name(contract);
        msg_t ack = { protobuf::msg_t::SUB_MKT, &sub_mkt };
        if (!sub_mkt.is_local())
        {
            md_->send(ack, receptor);
        }
        else
        {
            std::unique_lock<std::mutex> lock(mutex_);
            md_->send(ack, get_mcacher(receptor));
        }
    }
    else if (msg.type == protobuf::msg_t::UNS_SYM)
    {
        auto& uns = *static_cast<unsubscription_t*>(msg.buf);
        msg_t uns_mkt = { protobuf::msg_t::UNS_MKT, &uns };
        std::set<std::shared_ptr<receptor_i>> mcachers;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mcachers = del_mcachers(receptor);
        }

        // 非 local 订阅（SUB_SYM 未设 is_local）直接挂在 md 上，没有 mcacher：以订阅者本身退订
        if (mcachers.empty())
        {
            md_->send(uns_mkt, receptor);
            return;
        }

        for (auto mcacher : mcachers)
        {
            md_->send(uns_mkt, mcacher);
        }
    }
    else if (msg.type == protobuf::msg_t::SUB_SIG)
    {
        auto& sub_sig = *static_cast<subscription_signal_t*>(msg.buf);
        PLOUTUS_LOGI("{} subscribe signal {}", k_log_tag, sub_sig.subscription().name());
				      
        std::unique_lock<std::mutex> lock(mutex_);
        auto& signal_name = sub_sig.subscription().name();
        if (!check_signal_subscription(sub_sig, receptor))
        {
            return;
        }

        auto batcher = get_batcher(sub_sig.is_local(), receptor);
        auto calc = get_calc(sub_sig);
        calc->add(get_wrapper(sub_sig.is_local(), receptor));
        auto contract = symbol_parser_t::get_contract(signal_parser_t::get_port(signal_name));
        get_map_reducer(contract)->add(calc, batcher);

        if (signal_parser_t::has_dep(signal_name))
        {
            contract = symbol_parser_t::get_contract(signal_parser_t::get_dep(signal_name));
            get_map_reducer(contract)->add(calc, batcher);
        }
    }
    else if (msg.type == protobuf::msg_t::UNS_SIG)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto wrappers = del_wrappers(receptor);
        auto calcs = del_calcs(wrappers);
        del_map_reducers(calcs);
        del_batcher(receptor);
        unsubscription_result_t result;
        result.set_is_complete(true);
        msg_t ack = { msg_t::AKU_SIG, &result };
        receptor->recv(ack);
    }
    else
    {
        PLOUTUS_LOGD("[signal_server] msg.type {}", msg.type);
        return;
    }
}

bool signal_server_t::check_signal_subscription(const subscription_signal_t& sub_sig, std::shared_ptr<receptor_i> receptor)
{
    if (signal_parser_t::is_valid(sub_sig.subscription().name()))
    {
        return true;
    }

    if (!sub_sig.is_local())
    {
        subscription_result_t result;
        result.set_name(sub_sig.subscription().name());
        result.set_is_accept(false);
        msg_t ack = { protobuf::msg_t::ACK_SIG, &result };
        receptor->recv(ack);
    }
    else
    {
        signal_t signal{};
        signal.name = sub_sig.subscription().name();
        signal.is_accept = false;
        msg_t ack = { protobuf::msg_t::ACK_SIG, &signal };
        receptor->recv(ack);
    }
    return false;
}

std::shared_ptr<map_reducer_t> signal_server_t::get_map_reducer(const std::string& contract)
{
    auto it = contract2mapreducer_.find(contract);
    if (it == contract2mapreducer_.end())
    {
        contract2mapreducer_[contract] = map_reducer_t::new_map_reducer(contract, md_, multi_thread_);
    }
    return contract2mapreducer_[contract];
}

std::shared_ptr<calc_t> signal_server_t::get_calc(const protobuf::subscription_signal_t& sub_sig)
{
    auto& name = sub_sig.subscription().name();
    auto it = signal2calc_.find(name);
    if (it == signal2calc_.end())
    {
        signal2calc_[name].reset(new calc_t(name));
    }
    return signal2calc_[name];
}

std::shared_ptr<merger_t> signal_server_t::get_merger(const std::shared_ptr<i::receptor_i>& receptor)
{
    auto it = recp2merger_.find(receptor); 
    if (it == recp2merger_.end())
    {
        it = recp2merger_.emplace(std::weak_ptr<i::receptor_i>(receptor), std::shared_ptr<merger_t>(new merger_t(receptor))).first;
    }
    return it->second;
}

std::shared_ptr<pinger_t> signal_server_t::get_pinger(const std::shared_ptr<i::receptor_i>& receptor)
{
    auto it = recp2pinger_.find(receptor);
    if (it == recp2pinger_.end())
    {
        it = recp2pinger_.emplace(std::weak_ptr<i::receptor_i>(receptor), std::shared_ptr<pinger_t>(new pinger_t(receptor))).first;
    }
    return it->second;
}

std::shared_ptr<batcher_i> signal_server_t::get_batcher(bool local, const std::shared_ptr<i::receptor_i>& receptor)
{
    return local ? std::dynamic_pointer_cast<batcher_i>(get_pinger(receptor)) : std::dynamic_pointer_cast<batcher_i>(get_merger(receptor));
}

std::shared_ptr<receptor_i> signal_server_t::get_mcacher(const std::shared_ptr<i::receptor_i>& receptor)
{
    auto mcacher = std::shared_ptr<i::receptor_i>(new md_cacher_t(receptor, std::shared_ptr<pinger_t>()));
    recp2mcacher_.insert(std::make_pair(std::weak_ptr<i::receptor_i>(receptor), mcacher));
    return mcacher;
}

std::shared_ptr<receptor_i> signal_server_t::get_wrapper(bool local, const std::shared_ptr<i::receptor_i>& receptor)
{
    auto wrapper = (local ? std::shared_ptr<receptor_i>(new cacher_t(receptor, get_pinger(receptor))) : get_merger(receptor));
    recp2wrapper_.insert(std::make_pair(std::weak_ptr<i::receptor_i>(receptor), wrapper));
    return wrapper;
}

void signal_server_t::del_batcher(const std::shared_ptr<i::receptor_i>& receptor)
{
    recp2merger_.erase(std::weak_ptr<i::receptor_i>(receptor));
    recp2pinger_.erase(std::weak_ptr<i::receptor_i>(receptor));
}

std::set<std::shared_ptr<receptor_i>> signal_server_t::del_wrappers(const std::shared_ptr<i::receptor_i>& receptor)
{
    std::set<std::shared_ptr<receptor_i>> deleted_wrappers;
    auto range = recp2wrapper_.equal_range(std::weak_ptr<i::receptor_i>(receptor));
    for (auto it = range.first; it != range.second; ++it)
    {
        deleted_wrappers.insert(it->second);
    }

    recp2wrapper_.erase(range.first, range.second);
    return deleted_wrappers;
}

std::set<std::shared_ptr<receptor_i>> signal_server_t::del_mcachers(const std::shared_ptr<i::receptor_i>& receptor)
{
    std::set<std::shared_ptr<receptor_i>> deleted_mcachers;
    auto range = recp2mcacher_.equal_range(std::weak_ptr<i::receptor_i>(receptor));
    for (auto it = range.first; it != range.second; ++it)
    {
        deleted_mcachers.insert(it->second);
    }

    recp2mcacher_.erase(range.first, range.second);
    return deleted_mcachers;
}

std::set<std::shared_ptr<receptor_i>> signal_server_t::del_calcs(const std::set<std::shared_ptr<i::receptor_i>>& deleted_receptors)
{
    std::set<std::shared_ptr<receptor_i>> deleted_calcs;
    for (auto it = signal2calc_.begin(); it != signal2calc_.end();)
    {
        auto calc = it->second;
        calc->del(deleted_receptors);
        if (calc->empty())
        {
            deleted_calcs.insert(calc);
            it = signal2calc_.erase(it);
            continue;
        }
        ++it;
    }
    return deleted_calcs;
}

void signal_server_t::del_map_reducers(const std::set<std::shared_ptr<receptor_i>>& deleted_calcs)
{
    unsubscription_t uns;
    msg_t msg = { protobuf::msg_t::UNS_MKT, &uns };
    for (auto it = contract2mapreducer_.begin(); it != contract2mapreducer_.end();)
    {
        auto& map_reducer = it->second;
        map_reducer->del(deleted_calcs);
        if (map_reducer->empty())
        {
            md_->send(msg, map_reducer);
            it = contract2mapreducer_.erase(it);
            continue;
        }
        ++it;
    }
}

