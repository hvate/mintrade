/* 2016 Zhenyu Wu
 * All rights reserved.
 */

#include "strategy_manager_t.h"
#include "../protobuf/msg_t.h"

using namespace ploutus;
using namespace ploutus::trade;
using ploutus::protobuf::msg_t;
using std::unique_lock;
using std::recursive_mutex;

strategy_manager_t::strategy_manager_t(const std::shared_ptr<order_handler_i> & handler):
    order_handler_i(handler)
{
}

std::shared_ptr<strategy_manager_t> strategy_manager_t::new_strategy_manager(
        const std::shared_ptr<order_handler_i> & handler)
{
    return std::shared_ptr<strategy_manager_t>(
            new strategy_manager_t(handler));
}

void strategy_manager_t::add(
        const uint64_t id,
        const std::shared_ptr<i::receptor_i> & strategy)
{
    unique_lock<recursive_mutex> lock(mutex_);
    strategies_[id] = strategy;
}

std::shared_ptr<i::receptor_i> strategy_manager_t::get(const uint64_t id)
{
    return strategies_[id];
}

void strategy_manager_t::del(const uint64_t id)
{
    strategies_.erase(id);
}

bool strategy_manager_t::pre_place_order(
        protobuf::place_order_t &,
        protobuf::order_result_t &)
{
    return true;
}

bool strategy_manager_t::post_place_order(
        protobuf::place_order_t &,
        protobuf::order_result_t & result,
        const bool success)
{
    if (!success)
    {
        unique_lock<recursive_mutex> lock(mutex_);
        del(result.local_id());
    }
    return success;
}

void strategy_manager_t::pre_on_result(
        protobuf::order_result_t &)
{
}

void strategy_manager_t::post_on_result(
        protobuf::order_result_t & result)
{
    unique_lock<recursive_mutex> lock(mutex_);
    // time_condition:0 IOC, 1 GFD
    if (result.time_condition()==protobuf::place_order_t::GFD)
    {
        get(result.local_id())->recv(msg_t{msg_t::ORD_STS, &result});
    }
    else if(result.time_condition()==protobuf::place_order_t::IOC)
    {
        if (result.done() || result.status()==protobuf::order_result_t::ACCEPT)
        {
            get(result.local_id())->recv(msg_t{msg_t::ORD_STS, &result});
        }
    }
    if (result.done())
    {
        del(result.local_id());
    }
}
