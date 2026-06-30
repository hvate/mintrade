/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_handler_i 实现 — place_order/on_result 先 pre 后 delegate 再 post 的装饰器链模板。
 */

#include "order_handler_i.h"

using namespace ploutus::trade;

order_handler_i::order_handler_i(const std::shared_ptr<order_handler_i>& decoratee)
    : decoratee_(decoratee)
{
}

order_handler_i::~order_handler_i()
{
}

bool order_handler_i::place_order(protobuf::place_order_t& order, protobuf::order_result_t& result)
{
    if (!pre_place_order(order, result))
    {
        post_place_order(order, result, false);
        return false;
    }

    return post_place_order(order, result, (decoratee_ ? decoratee_->place_order(order, result) : true));  // decoratee_ --> strategy_manager
}

void order_handler_i::on_result(protobuf::order_result_t& result)
{
    pre_on_result(result);
    if (decoratee_)
    {
        decoratee_->on_result(result);
    }

    post_on_result(result);
}

void order_handler_i::on_position(const protobuf::query_position_t& pos)
{
    if (decoratee_)
    {
        decoratee_->on_position(pos);
    }
}

void order_handler_i::on_capital(const protobuf::query_customercapital_t& cap)
{
    if (decoratee_)
    {
        decoratee_->on_capital(cap);
    }
}
