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
#include "algorithm_factory_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/signal_parser_t.h"

#include <cmath>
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
        if (shut_down_) return;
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

void signal_server_t::run_deferred(deferred_t& deferred)
{
    for (auto& action : deferred)
    {
        try
        {
            action();
        }
        catch (const std::exception& e)
        {
            PLOUTUS_LOGE("{} deferred callback threw: {}", k_log_tag, e.what());
        }
        catch (...)
        {
            PLOUTUS_LOGE("{} deferred callback threw unknown exception", k_log_tag);
        }
    }
    deferred.clear();
}

void signal_server_t::ignore_after_shutdown(const char* what)
{
    PLOUTUS_LOGW("{} {} ignored after shutdown", k_log_tag, what);
}

void signal_server_t::send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    switch (msg.type)
    {
        case msg_t::SUB_SYM:
            sub_sym(*static_cast<subscription_t*>(msg.buf), receptor);
            break;

        case msg_t::UNS_SYM:
            uns_sym(*static_cast<unsubscription_t*>(msg.buf), receptor);
            break;

        case msg_t::SUB_SIG:
            sub_sig(*static_cast<const subscription_signal_t*>(msg.buf), receptor);
            break;

        case msg_t::UNS_SIG:
            uns_sig(receptor);
            break;

        default:
            PLOUTUS_LOGW("{} unexpected msg type {}", k_log_tag, static_cast<int>(msg.type));
            break;
    }
}

void signal_server_t::sub_sym(subscription_t& sub_mkt, const std::shared_ptr<receptor_i>& receptor)
{
    PLOUTUS_LOGI("{} subscribe mkt data symbol {}", k_log_tag, sub_mkt.name());
    const bool known = symbol_parser_t::has_contract(sub_mkt.name());
    std::shared_ptr<receptor_i> target = receptor;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shut_down_) return ignore_after_shutdown("SUB_SYM");

        if (known && sub_mkt.is_local()) target = get_mcacher(receptor);
    }

    if (!known)
    {
        reject_sym(sub_mkt, receptor);
        return;
    }

    sub_mkt.set_name(symbol_parser_t::get_contract(sub_mkt.name()));
    msg_t sub = { msg_t::SUB_MKT, &sub_mkt };
    md_->send(sub, target);
}

void signal_server_t::uns_sym(unsubscription_t& uns, const std::shared_ptr<receptor_i>& receptor)
{
    std::set<std::shared_ptr<receptor_i>> mcachers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shut_down_) return ignore_after_shutdown("UNS_SYM");

        mcachers = del_mcachers(receptor);
    }

    msg_t uns_mkt = { msg_t::UNS_MKT, &uns };
    // 非 local 订阅（SUB_SYM 未设 is_local）直接挂在 md 上，没有 mcacher：以订阅者本身退订
    if (mcachers.empty())
    {
        md_->send(uns_mkt, receptor);
        return;
    }

    for (const auto& mcacher : mcachers)
    {
        md_->send(uns_mkt, mcacher);
    }
}

void signal_server_t::sub_sig(const subscription_signal_t& sub_sig, const std::shared_ptr<receptor_i>& receptor)
{
    const auto& name = sub_sig.subscription().name();
    PLOUTUS_LOGI("{} subscribe signal {}", k_log_tag, name);
    // 配置检查只读配置、不碰账本，放在锁外
    const bool supported = signal_parser_t::is_valid(name) && algorithm_factory_t::is_supported(name);

    deferred_t deferred;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shut_down_) return ignore_after_shutdown("SUB_SIG");

        if (supported) add_signal(sub_sig, receptor, deferred);
    }

    if (!supported)
    {
        reject_sig(sub_sig, receptor);
        return;
    }
    run_deferred(deferred);
}

void signal_server_t::uns_sig(const std::shared_ptr<receptor_i>& receptor)
{
    deferred_t deferred;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shut_down_) return ignore_after_shutdown("UNS_SIG");

        const auto wrappers = del_wrappers(receptor);
        const auto batchers = del_batchers(receptor);
        const auto calcs = del_calcs(wrappers);
        del_map_reducers(calcs, batchers, deferred);
    }
    run_deferred(deferred);

    // 已经开始的那次分发仍可能把一条 tick 送到刚拆掉的 merger / pinger，之后不会再有
    unsubscription_result_t result;
    result.set_is_complete(true);
    msg_t ack = { msg_t::AKU_SIG, &result };
    receptor->recv(ack);
}

void signal_server_t::reject_sym(const subscription_t& sub_mkt, const std::shared_ptr<receptor_i>& receptor)
{
    if (!sub_mkt.is_local())
    {
        subscription_result_t result;
        result.set_name(sub_mkt.name());
        result.set_is_accept(false);
        msg_t ack = { msg_t::ACK_MKT, &result };
        receptor->recv(ack);
        return;
    }

    ploutus::types::market_data_t md;
    md.is_accept = false;
    md.contract = sub_mkt.name();
    msg_t ack = { msg_t::ACK_MKT, &md };
    receptor->recv(ack);
}

void signal_server_t::reject_sig(const subscription_signal_t& sub_sig, const std::shared_ptr<receptor_i>& receptor)
{
    PLOUTUS_LOGW("{} reject signal {}: invalid or unsupported config", k_log_tag, sub_sig.subscription().name());
    if (!sub_sig.is_local())
    {
        subscription_result_t result;
        result.set_name(sub_sig.subscription().name());
        result.set_is_accept(false);
        msg_t ack = { msg_t::ACK_SIG, &result };
        receptor->recv(ack);
        return;
    }

    signal_t signal{};
    signal.name = sub_sig.subscription().name();
    signal.value = NAN;
    signal.is_accept = false;
    msg_t ack = { msg_t::ACK_SIG, &signal };
    receptor->recv(ack);
}

void signal_server_t::add_signal(const subscription_signal_t& sub_sig, const std::shared_ptr<receptor_i>& receptor, deferred_t& deferred)
{
    const auto& name = sub_sig.subscription().name();
    const bool local = sub_sig.is_local();
    auto batcher = get_batcher(local, receptor);
    auto calc = get_calc(name, deferred);
    auto wrapper = get_wrapper(local, receptor);

    // calc 已有结论（已就绪 / 已出错）时这个新下游的 ACK_SIG 由这里放锁后回；否则等 calc 收齐 ACK_MKT 统一回
    const ack_state_t sig_state = calc->add(wrapper);
    if (sig_state != ack_state_t::kPending)
    {
        const bool accept = sig_state == ack_state_t::kAccepted;
        deferred.push_back([name, wrapper, accept] {
            subscription_result_t result;
            result.set_name(name);
            result.set_is_accept(accept);
            msg_t ack = { msg_t::ACK_SIG, &result };
            wrapper->recv(ack);
        });
    }

    // port 与 dep 是同一个合约时只登记一次
    std::set<std::string> contracts{ symbol_parser_t::get_contract(signal_parser_t::get_port(name)) };
    if (signal_parser_t::has_dep(name)) contracts.insert(symbol_parser_t::get_contract(signal_parser_t::get_dep(name)));

    for (const auto& contract : contracts)
    {
        // map_reducer 已有 md 结论时由这里放锁后把 ACK_MKT 交给 calc；否则等 md 应答时 map_reducer 统一回
        const ack_state_t mkt_state = get_map_reducer(contract, deferred)->add(calc, batcher);
        if (mkt_state == ack_state_t::kPending) continue;

        const bool accept = mkt_state == ack_state_t::kAccepted;
        deferred.push_back([contract, calc, accept] {
            subscription_result_t result;
            result.set_name(contract);
            result.set_is_accept(accept);
            msg_t ack = { msg_t::ACK_MKT, &result };
            calc->recv(ack);
        });
    }
}

std::shared_ptr<map_reducer_t> signal_server_t::get_map_reducer(const std::string& contract, deferred_t& deferred)
{
    auto it = contract2mapreducer_.find(contract);
    if (it != contract2mapreducer_.end() && it->second->erred())
    {
        // md 拒过这个合约：换一个新节点重新订阅（旧节点没订上，不发 UNS_MKT）
        PLOUTUS_LOGI("{} contract {} was rejected by md, subscribe again", k_log_tag, contract);
        contract2mapreducer_.erase(it);
        it = contract2mapreducer_.end();
    }

    if (it == contract2mapreducer_.end())
    {
        auto reducer = map_reducer_t::new_map_reducer(contract, multi_thread_);
        it = contract2mapreducer_.emplace(contract, reducer).first;
        auto md = md_;
        deferred.push_back([reducer, md] { reducer->subscribe(md); });
    }
    return it->second;
}

std::shared_ptr<calc_t> signal_server_t::get_calc(const std::string& name, deferred_t& deferred)
{
    auto it = signal2calc_.find(name);
    if (it != signal2calc_.end() && it->second->erred())
    {
        // 上次行情订阅被拒：旧 calc 从各 map_reducer 摘掉，建新的重来
        PLOUTUS_LOGI("{} signal {} was rejected before, rebuild calc", k_log_tag, name);
        const std::set<std::shared_ptr<receptor_i>> stale{ it->second };
        signal2calc_.erase(it);
        del_map_reducers(stale, {}, deferred);
        it = signal2calc_.end();
    }

    if (it == signal2calc_.end()) it = signal2calc_.emplace(name, std::make_shared<calc_t>(name)).first;
    return it->second;
}

std::shared_ptr<merger_t> signal_server_t::get_merger(const std::shared_ptr<i::receptor_i>& receptor)
{
    auto it = recp2merger_.find(receptor);
    if (it == recp2merger_.end()) it = recp2merger_.emplace(std::weak_ptr<i::receptor_i>(receptor), std::make_shared<merger_t>(receptor)).first;
    return it->second;
}

std::shared_ptr<pinger_t> signal_server_t::get_pinger(const std::shared_ptr<i::receptor_i>& receptor)
{
    auto it = recp2pinger_.find(receptor);
    if (it == recp2pinger_.end()) it = recp2pinger_.emplace(std::weak_ptr<i::receptor_i>(receptor), std::make_shared<pinger_t>(receptor)).first;
    return it->second;
}

std::shared_ptr<batcher_i> signal_server_t::get_batcher(bool local, const std::shared_ptr<i::receptor_i>& receptor)
{
    return local ? std::static_pointer_cast<batcher_i>(get_pinger(receptor)) : std::static_pointer_cast<batcher_i>(get_merger(receptor));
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

std::set<std::shared_ptr<batcher_i>> signal_server_t::del_batchers(const std::shared_ptr<i::receptor_i>& receptor)
{
    std::set<std::shared_ptr<batcher_i>> deleted_batchers;
    auto merger = recp2merger_.find(receptor);
    if (merger != recp2merger_.end())
    {
        deleted_batchers.insert(merger->second);
        recp2merger_.erase(merger);
    }

    auto pinger = recp2pinger_.find(receptor);
    if (pinger != recp2pinger_.end())
    {
        deleted_batchers.insert(pinger->second);
        recp2pinger_.erase(pinger);
    }
    return deleted_batchers;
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

void signal_server_t::del_map_reducers(const std::set<std::shared_ptr<receptor_i>>& calcs, const std::set<std::shared_ptr<batcher_i>>& batchers, deferred_t& deferred)
{
    for (auto it = contract2mapreducer_.begin(); it != contract2mapreducer_.end();)
    {
        auto reducer = it->second;
        reducer->del(calcs, batchers);
        if (!reducer->empty())
        {
            ++it;
            continue;
        }

        it = contract2mapreducer_.erase(it);
        // 被 md 拒过的合约没订上，不用退
        if (reducer->erred()) continue;

        auto md = md_;
        deferred.push_back([reducer, md] {
            unsubscription_t uns;
            uns.set_name(reducer->contract());
            msg_t msg = { msg_t::UNS_MKT, &uns };
            md->send(msg, reducer);
        });
    }
}
