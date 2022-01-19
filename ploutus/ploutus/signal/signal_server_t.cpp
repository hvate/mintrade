/* 2016 Ping Xu
 * All rights reserved.
 */
#include "signal_server_t.h"

#include "cacher_t.h"
#include "../utils/symbol_parser_t.h"
#include "../utils/signal_parser_t.h"
#include "protobuf/subscription_t.pb.h"
#include "signal_t.h"
#include "../../log/logger_t.h"

using namespace ploutus::signal;
using namespace ploutus;

using std::string;
using std::shared_ptr;
using std::dynamic_pointer_cast;
using std::unique_lock;
using std::mutex;
using std::set;
using ploutus::log::logger_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::msg_t;
using ploutus::signal::calc_t;
using ploutus::i::receptor_i;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::signal_parser_t;

static const char * const _LOG = "[SignalServer]: ";

signal_server_t::signal_server_t(
        shared_ptr<i::sender_i> md,
        bool multthread):
    md_(md),
    multthread_(multthread)
{
}

shared_ptr<signal_server_t> signal_server_t::new_signal_server(
        shared_ptr<i::sender_i> md,
        bool multthread)
{
    return shared_ptr<signal_server_t> (new signal_server_t(md, multthread));
}

signal_server_t::~signal_server_t()
{
}

void signal_server_t::send(protobuf::msg_t & msg, shared_ptr<receptor_i> receptor)
{
    if (msg.type==protobuf::msg_t::SUB_SYM)
    {
        auto & sub_mkt = *static_cast<subscription_t *>(msg.buf);
        logger_t::info("{} subscribe mkt data symbol {}", _LOG, sub_mkt.name());
        if (!symbol_parser_t::has_contract(sub_mkt.name()))
        {
            subscription_result_t result;
            result.set_name(sub_mkt.name());
            result.set_is_accept(false);
            msg_t ack = {protobuf::msg_t::ACK_MKT, &result};
            receptor->recv(ack);
            return;
        }
        auto contract = symbol_parser_t::get_contract(sub_mkt.name());
        sub_mkt.set_name(contract);
        msg_t msg = {protobuf::msg_t::SUB_MKT, &sub_mkt};
        if (!sub_mkt.is_local())
        {
            md_->send(msg, receptor);
        }
        else
        {
            unique_lock<mutex> lock(mutex_);
            md_->send(msg, get_mcacher(receptor));
        }
    }
    else if (msg.type==protobuf::msg_t::UNS_SYM)
    {
        auto & uns = *static_cast<unsubscription_t *>(msg.buf);
        msg_t msg = {protobuf::msg_t::UNS_MKT, &uns};
        md_->send(msg, receptor);
        auto mcachers = del_mcachers(receptor);
        for (auto mcacher : mcachers)
        {
            md_->send(msg, mcacher);
        }

    }
    else if (msg.type==protobuf::msg_t::SUB_SIG)
    {
        auto & sub_sig = *static_cast<subscription_signal_t *>(msg.buf);
        //logger_t::info("{} subscribe signal {}", _LOG, sub_sig.subscription().name());
				      
        auto & signal_name = sub_sig.subscription().name();
        unique_lock<mutex> lock(mutex_);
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
        unique_lock<mutex> lock(mutex_);
        del_map_reducers(del_calcs(del_wrappers(receptor)));
        del_batcher(receptor);
        unsubscription_result_t result;
        result.set_is_complete(true);
        msg_t ack = {msg_t::AKU_SIG, &result};
        receptor->recv(ack);
    }
    else
    {
        assert(false);
    }
}

bool signal_server_t::check_signal_subscription(
        const subscription_signal_t & sub_sig,
        shared_ptr<receptor_i> receptor)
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
        msg_t ack = {protobuf::msg_t::ACK_SIG, &result};
        receptor->recv(ack);
    }
    else
    {
        signal_t signal{};
        signal.name = sub_sig.subscription().name();
        signal.is_accept = false;
        msg_t ack = {protobuf::msg_t::ACK_SIG, &signal};
        receptor->recv(ack);
    }

    return false;
}

shared_ptr<map_reducer_t> signal_server_t::get_map_reducer(
        const std::string & contract)
{
    auto it = contract2mapreducer_.find(contract);
    if (it == contract2mapreducer_.end())
    {
        contract2mapreducer_[contract]=
                map_reducer_t::new_map_reducer(
                        contract, md_, multthread_);
    }
    return contract2mapreducer_[contract];
}

shared_ptr<calc_t> signal_server_t::get_calc(
        const protobuf::subscription_signal_t & sub_sig)
{
    auto & name = sub_sig.subscription().name();
    auto it = signal2calc_.find(name);
    if (it == signal2calc_.end())
    {
        signal2calc_[name].reset(new calc_t(name));
    }
    return signal2calc_[name];
}

shared_ptr<merger_t> signal_server_t::get_merger(
        const shared_ptr<i::receptor_i> & receptor)
{
    if (recp2merger_.find(receptor) == recp2merger_.end())
    {
        recp2merger_[receptor].reset(new merger_t(receptor));
    }
    return recp2merger_[receptor];
}

shared_ptr<pinger_t> signal_server_t::get_pinger(
        const shared_ptr<i::receptor_i> & receptor)
{
    if (recp2pinger_.find(receptor) == recp2pinger_.end())
    {
        recp2pinger_[receptor].reset(new pinger_t(receptor));
    }
    return recp2pinger_[receptor];
}

shared_ptr<batcher_i> signal_server_t::get_batcher(
        bool local,
        const shared_ptr<i::receptor_i> & receptor)
{
    return local
        ? dynamic_pointer_cast<batcher_i>(get_pinger(receptor))
        : dynamic_pointer_cast<batcher_i>(get_merger(receptor));
}

shared_ptr<receptor_i> signal_server_t::get_mcacher(
        const shared_ptr<i::receptor_i> & receptor)
{
    auto mcacher = shared_ptr<i::receptor_i>(
            new md_cacher_t(receptor, shared_ptr<pinger_t>()));
    recp2mcacher_.insert(make_pair(receptor, mcacher));
    return mcacher;
}

shared_ptr<receptor_i> signal_server_t::get_wrapper(
        bool local,
        const shared_ptr<i::receptor_i> & receptor)
{
    auto wrapper = (local
            ? shared_ptr<receptor_i>(
                new cacher_t(receptor, get_pinger(receptor)))
            : get_merger(receptor));
    recp2wrapper_.insert(make_pair(receptor, wrapper));
    return wrapper;
}

void signal_server_t::del_batcher(
        const shared_ptr<i::receptor_i> & receptor)
{
    recp2merger_.erase(receptor);
    recp2pinger_.erase(receptor);
}

set<shared_ptr<receptor_i>> signal_server_t::del_wrappers(
        const shared_ptr<i::receptor_i> & receptor)
{
    set<shared_ptr<receptor_i>> deleted_wrappers;
    auto range = recp2wrapper_.equal_range(receptor);
    for (auto it = range.first; it != range.second; ++it)
    {
        deleted_wrappers.insert(it->second);
    }
    recp2wrapper_.erase(range.first, range.second);
    return deleted_wrappers;
}

set<shared_ptr<receptor_i>> signal_server_t::del_mcachers(
        const shared_ptr<i::receptor_i> & receptor)
{
    set<shared_ptr<receptor_i>> deleted_mcachers;
    auto range = recp2mcacher_.equal_range(receptor);
    for (auto it = range.first; it != range.second; ++it)
    {
        deleted_mcachers.insert(it->second);
    }
    recp2mcacher_.erase(range.first, range.second);
    return deleted_mcachers;
}

set<shared_ptr<receptor_i>> signal_server_t::del_calcs(
        const set<shared_ptr<i::receptor_i>> & deleted_receptors)
{
    set<shared_ptr<receptor_i>> deleted_calcs;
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

void signal_server_t::del_map_reducers(
        const set<shared_ptr<receptor_i>> & deleted_calcs)
{
    unsubscription_t uns;
    msg_t msg = {protobuf::msg_t::UNS_MKT, &uns};
    for (auto it = contract2mapreducer_.begin(); it != contract2mapreducer_.end();)
    {
        auto & map_reducer = it->second;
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
