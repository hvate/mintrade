/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_manager_t 实现 — add/get/del 管理 strategies_ 表，回报 post_on_result 转发 ORD_STS。
 */

#include "strategy_manager_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus;
using namespace ploutus::trade;
using ploutus::protobuf::msg_t;

strategy_manager_t::strategy_manager_t(const std::shared_ptr<order_handler_i>& handler)
    : order_handler_i(handler)
{
}

std::shared_ptr<strategy_manager_t> strategy_manager_t::new_strategy_manager(const std::shared_ptr<order_handler_i>& handler)
{
    return std::shared_ptr<strategy_manager_t>(new strategy_manager_t(handler));
}

void strategy_manager_t::add(const uint64_t id, const std::shared_ptr<i::receptor_i>& strategy)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    strategies_[id] = strategy;
}

bool strategy_manager_t::has_receptor_for_test(const uint64_t id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    return strategies_.find(id) != strategies_.end();
}

std::shared_ptr<i::receptor_i> strategy_manager_t::get(const uint64_t id)
{
    const auto it = strategies_.find(id);
    if (it == strategies_.end())
    {
        return nullptr;
    }
    return it->second;
}

void strategy_manager_t::del(const uint64_t id)
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    strategies_.erase(id);
}

// local_id 由 Ts 在更外层分配，此处登记策略 receptor 供回报路由
bool strategy_manager_t::pre_place_order(protobuf::place_order_t&, protobuf::order_result_t&)
{
    return true;
}

bool strategy_manager_t::post_place_order(protobuf::place_order_t&, protobuf::order_result_t& result, const bool success)
{
    if (!success)
    {
        std::unique_lock<std::recursive_mutex> lock(mutex_);
        del(result.local_id());
    }
    return success;
}

void strategy_manager_t::pre_on_result(protobuf::order_result_t&)
{
}

void strategy_manager_t::post_on_result(protobuf::order_result_t& result)
{
    // 按下单时登记的 local_id 将 ORD_STS 路由回对应策略 receptor
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    const auto forward_ord_sts = [&]()
    {
        auto receptor = get(result.local_id());
        if (!receptor)
        {
            PLOUTUS_LOGW("post_on_result no receptor local_id={} contract={} done={}",
                result.local_id(), result.contract(), result.done());
            return;
        }
        receptor->recv(msg_t{msg_t::ORD_STS, &result});
    };

    // time_condition:0 IOC, 1 GFD
    if (result.time_condition() == protobuf::place_order_t::GFD)
    {
        forward_ord_sts();
    }
    else if (result.time_condition() == protobuf::place_order_t::IOC)
    {
        if (result.done() || result.status() == protobuf::order_result_t::ACCEPT)
        {
            forward_ord_sts();
        }
    }

    if (result.done())
    {
        del(result.local_id());
    }
}

