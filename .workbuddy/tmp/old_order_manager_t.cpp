/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_manager_t 实现 — pre/post_place_order 与 on_result 钩子更新 id2state_ 成交量与 done 标志。
 */

#include "order_manager_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::trade;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

static const char* _LOG = "[OrderManager]: ";

order_manager_t::order_manager_t(const std::shared_ptr<order_handler_i>& decoratee)
  : order_handler_i(decoratee)
{
}

std::shared_ptr<order_manager_t> order_manager_t::new_order_manager(const std::shared_ptr<order_handler_i>& decoratee)
{
    return std::shared_ptr<order_manager_t>(new order_manager_t(decoratee));
}

order_manager_t::~order_manager_t()
{
}

bool order_manager_t::pre_place_order(place_order_t& order, order_result_t& result)
{
    auto id = result.local_id();
    std::unique_lock<std::mutex> lock(mutex_);
    id2state_[id].filled_volume = 0;
    id2state_[id].cancel_volume = 0;
    id2state_[id].place_order = order;
    id2state_[id].avg_filled_price = 0;
    id2state_[id].remain_volume = order.volume();
    id2state_[id].done = false;
    return true;
}

bool order_manager_t::post_place_order(place_order_t& order, order_result_t& result, const bool success)
{
    if (!success)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        id2state_.erase(result.local_id());
    }
    return success;
}

std::size_t order_manager_t::tracked_order_count() const
{
    std::unique_lock<std::mutex> lock(mutex_);
    return id2state_.size();
}

bool order_manager_t::has_tracked_order(const uint64_t local_id) const
{
    std::unique_lock<std::mutex> lock(mutex_);
    return id2state_.find(local_id) != id2state_.end();
}

void order_manager_t::pre_on_result(order_result_t& result)
{
    std::unique_lock<std::mutex> lock(mutex_);
    auto id = result.local_id();
    auto& state = id2state_[id];
    if (state.done)
    {
        PLOUTUS_LOGW("[pre_on_result] {} contract {} is already done!", _LOG, id);
    }

    if (result.filled_volume() > 0 && result.has_price() && result.has_volume())
    {
        int64_t prev_filled = state.filled_volume;
        int64_t new_filled = result.filled_volume();
        int64_t incremental = new_filled - prev_filled;
        if (incremental > 0)
        {
            state.avg_filled_price = (state.avg_filled_price * prev_filled + result.price() * incremental) / new_filled;
        }
    }

    state.cancel_volume = result.cancel_volume();
    state.filled_volume = result.filled_volume();
    state.remain_volume = result.remain_volume();
    state.order_results.push_back(result);
    state.done = result.done();
}

void order_manager_t::post_on_result(order_result_t& )
{
    return;
}

