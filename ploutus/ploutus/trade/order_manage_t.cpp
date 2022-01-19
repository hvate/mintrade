#include "order_manage_t.h"
#include "../../log/logger_t.h"

using namespace ploutus::trade;

using ploutus::protobuf::place_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::log::logger_t;
using std::shared_ptr;
using std::unique_lock;
using std::mutex;

static const char * _LOG = "[OrderManager]: ";

order_manage_t::order_manage_t(
        const std::shared_ptr<order_handler_i> & decoratee):
    order_handler_i(decoratee)
{
}

shared_ptr<order_manage_t> order_manage_t::new_order_manager(
        const std::shared_ptr<order_handler_i> & decoratee)
{
    return shared_ptr<order_manage_t>(new order_manage_t(decoratee));
}

order_manage_t::~order_manage_t()
{
}

bool order_manage_t::pre_place_order(
        place_order_t & order,
        order_result_t & result)
{
    auto id = result.local_id();
    unique_lock<mutex> lock(mutex_);
    logger_t::info("debug -1");
    id2state_[id].place_order = order;
    id2state_[id].filled_volume = 0;
    id2state_[id].remain_volume = order.volume();
    id2state_[id].cancel_volume = 0;
    id2state_[id].avg_filled_price = 0;
    id2state_[id].done = false;
    return true;
}

bool order_manage_t::post_place_order(
        place_order_t & order,
        order_result_t & result,
        const bool success)
{
    if (!success)
    {
        unique_lock<mutex> lock(mutex_);
        auto id = result.local_id();
        id2state_[id].order_results.push_back(result);
        id2state_[id].done = result.done();
    }
    return success;
}

void order_manage_t::pre_on_result(order_result_t & result)
{
    unique_lock<mutex> lock(mutex_);
    auto id = result.local_id();
    auto & state = id2state_[id];
    if (state.done)
    {
        logger_t::warn("[pre_on_result] {} contract {} is already done!", _LOG, id);
    }

    if (result.has_price() && result.has_volume())
    {
        state.avg_filled_price
            = (state.avg_filled_price*state.filled_volume + result.volume()*result.price())
            / result.filled_volume();
    }
    state.cancel_volume = result.cancel_volume();
    state.filled_volume = result.filled_volume();
    state.remain_volume = result.remain_volume();
    state.order_results.push_back(result);
    state.done = result.done();
}

void order_manage_t::post_on_result(
        order_result_t & )
{
    return;
}

