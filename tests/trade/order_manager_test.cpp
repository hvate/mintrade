/*
 * Unit tests for order_manager_t: the trade server's order lifecycle tables without a trade server.
 */

#include <protobuf/order_t.pb.h>
#include <ploutus/trade/order/order_manager_t.h>

#include <chrono>
#include <memory>
#include <vector>
#include <catch.hpp>

using namespace ploutus;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

using order_state_t = order_manager_t::order_state_t;
using cancel_step_t = order_manager_t::cancel_step_t;
using pending_request_t = order_manager_t::pending_request_t;

namespace
{
    order_result_t make_result(const order_result_t::status_t status, const bool done)
    {
        order_result_t result;
        result.set_status(status);
        result.set_done(done);
        return result;
    }

    cancel_order_t make_cancel(const uint64_t ts_id)
    {
        cancel_order_t cancel;
        cancel.set_local_id(ts_id);
        return cancel;
    }
} // namespace

TEST_CASE("order_manager_t keeps live orders in ts id order with stable references", "[trade][order_manager]")
{
    order_manager_t orders;
    REQUIRE(orders.size() == 0);
    REQUIRE(orders.find(1) == nullptr);

    order_state_t first;
    first.broker_session = "s1";
    auto& kept = orders.add(5, first);
    orders.add(3, order_state_t{});
    orders.add(9, order_state_t{});

    // 增删别的订单不影响已取到的引用
    REQUIRE(&kept == orders.find(5));
    REQUIRE(kept.broker_session == "s1");
    REQUIRE(orders.size() == 3);
    REQUIRE(orders.contains(3));
    REQUIRE_FALSE(orders.contains(4));
    const std::vector<uint64_t> expected{ 3, 5, 9 };
    REQUIRE(orders.ids() == expected);

    // 同号覆盖（重启接管的旧单）
    order_state_t replaced;
    replaced.broker_session = "s2";
    orders.add(5, replaced);
    REQUIRE(orders.size() == 3);
    REQUIRE(orders.find(5)->broker_session == "s2");
}

TEST_CASE("order_manager_t defers a cancel until the counter makes the order cancellable", "[trade][order_manager]")
{
    order_manager_t orders;
    auto& order = orders.add(1, order_state_t{});

    // 柜台还没给撤单所需编号：挂起
    REQUIRE(order_manager_t::prepare_cancel(order, make_cancel(1)) == cancel_step_t::deferred);
    REQUIRE(order.deferred_cancel);
    REQUIRE(order.deferred_cancel->local_id() == 1);

    // 还不能撤的回报不取出挂起的撤单
    REQUIRE_FALSE(order_manager_t::on_live_report(order, false, order_result_t::ACCEPT));
    REQUIRE(order.deferred_cancel);

    // 能撤了：取出交给调用方发，挂起的清掉
    const auto cancel = order_manager_t::on_live_report(order, true, order_result_t::ACCEPT);
    REQUIRE(cancel);
    REQUIRE(cancel->local_id() == 1);
    REQUIRE_FALSE(order.deferred_cancel);
    REQUIRE(order.ready_to_cancel);
    REQUIRE(order_manager_t::prepare_cancel(order, make_cancel(1)) == cancel_step_t::send);

    // 撤单在途时不重复发，也不挂起
    order.cancel_in_flight = true;
    REQUIRE(order_manager_t::prepare_cancel(order, make_cancel(1)) == cancel_step_t::skip);
    REQUIRE_FALSE(order.deferred_cancel);

    // 部分成交不清撤单在途，拒撤才清
    REQUIRE_FALSE(order_manager_t::on_live_report(order, true, order_result_t::PARTIAL));
    REQUIRE(order.cancel_in_flight);
    REQUIRE_FALSE(order_manager_t::on_live_report(order, true, order_result_t::CANCEL_REJECTED));
    REQUIRE_FALSE(order.cancel_in_flight);
    REQUIRE(order_manager_t::prepare_cancel(order, make_cancel(1)) == cancel_step_t::send);
}

TEST_CASE("order_manager_t settles pending requests by request kind", "[trade][order_manager]")
{
    order_manager_t orders;
    orders.mark_pending(1, pending_request_t::place);
    orders.mark_pending(2, pending_request_t::cancel);
    orders.mark_pending(3, pending_request_t::cancel);
    orders.mark_pending(4, pending_request_t::place);
    orders.mark_pending(4, pending_request_t::cancel);   // 同号覆盖
    REQUIRE(orders.pending_requests().at(4) == pending_request_t::cancel);

    // 下单请求见到任何回报即有结果
    orders.settle_request(1, make_result(order_result_t::ACCEPT, false));
    REQUIRE(orders.pending_requests().count(1) == 0);

    // 撤单请求：成交不算有结果，拒撤或结单才算
    orders.settle_request(2, make_result(order_result_t::PARTIAL, false));
    REQUIRE(orders.pending_requests().count(2) == 1);
    orders.settle_request(2, make_result(order_result_t::CANCEL_REJECTED, false));
    REQUIRE(orders.pending_requests().count(2) == 0);
    orders.settle_request(3, make_result(order_result_t::CANCEL, true));
    REQUIRE(orders.pending_requests().count(3) == 0);

    // 别的单的回报不动它
    orders.settle_request(9, make_result(order_result_t::CANCEL, true));
    REQUIRE(orders.pending_requests().size() == 1);
    REQUIRE(orders.needs_reconciliation());
}

TEST_CASE("order_manager_t completes an order out of the live and suspect tables", "[trade][order_manager]")
{
    order_manager_t orders;
    order_state_t child;
    child.parent_id = 7;
    orders.add(8, child);
    orders.add(9, order_state_t{});
    const auto now = std::chrono::steady_clock::now();
    REQUIRE(orders.mark_suspect(8, make_result(order_result_t::FILLED, true), now));
    REQUIRE(orders.needs_reconciliation());

    // 子单结束返回父单号，同时离开待核对表
    REQUIRE(orders.complete(8) == 7);
    REQUIRE_FALSE(orders.contains(8));
    REQUIRE(orders.find_suspect(8) == nullptr);
    REQUIRE_FALSE(orders.needs_reconciliation());

    REQUIRE(orders.complete(9) == 0);
    REQUIRE(orders.complete(9) == 0);   // 已不在表里
    REQUIRE(orders.size() == 0);
}

TEST_CASE("order_manager_t keeps the first rejection time of a suspect order", "[trade][order_manager]")
{
    order_manager_t orders;
    const auto first = std::chrono::steady_clock::now();
    const auto later = first + std::chrono::seconds(5);

    REQUIRE(orders.mark_suspect(4, make_result(order_result_t::FILLED, true), first));
    REQUIRE_FALSE(orders.mark_suspect(4, make_result(order_result_t::CANCEL, true), later));

    const auto* suspect = orders.find_suspect(4);
    REQUIRE(suspect != nullptr);
    REQUIRE(suspect->since == first);
    REQUIRE(suspect->last_report.status() == order_result_t::CANCEL);
    REQUIRE(suspect->attempts == 0);
    REQUIRE(orders.suspect_orders().size() == 1);
}

TEST_CASE("order_manager_t round-robins reconciliation over pending and suspect orders", "[trade][order_manager]")
{
    order_manager_t orders;
    REQUIRE_FALSE(orders.next_to_reconcile());

    orders.mark_pending(5, pending_request_t::place);
    orders.mark_pending(9, pending_request_t::cancel);
    orders.mark_suspect(7, make_result(order_result_t::FILLED, true), std::chrono::steady_clock::now());

    // 两张表合起来按单号轮转，到头后从最小的重来
    REQUIRE(*orders.next_to_reconcile() == 5);
    REQUIRE(*orders.next_to_reconcile() == 7);
    REQUIRE(*orders.next_to_reconcile() == 9);
    REQUIRE(*orders.next_to_reconcile() == 5);

    // 查过的那笔结掉后从它之后继续
    orders.complete(7);
    orders.settle_request(5, make_result(order_result_t::ACCEPT, false));
    REQUIRE(*orders.next_to_reconcile() == 9);
    REQUIRE(*orders.next_to_reconcile() == 9);

    orders.settle_request(9, make_result(order_result_t::CANCEL, true));
    REQUIRE_FALSE(orders.next_to_reconcile());
    REQUIRE_FALSE(orders.needs_reconciliation());
}

TEST_CASE("order_manager_t queues live orders for query without overwriting pending requests", "[trade][order_manager]")
{
    order_manager_t orders;
    orders.add(1, order_state_t{});
    orders.add(2, order_state_t{});
    orders.add(3, order_state_t{});
    orders.mark_pending(2, pending_request_t::cancel);

    const auto queued = orders.queue_live_orders([](const uint64_t ts_id) { return ts_id == 3; });
    REQUIRE(queued == 1);
    REQUIRE(orders.pending_requests().size() == 2);
    REQUIRE(orders.pending_requests().at(1) == pending_request_t::place);
    REQUIRE(orders.pending_requests().at(2) == pending_request_t::cancel);
    REQUIRE(orders.pending_requests().count(3) == 0);
}

TEST_CASE("order_manager_t keeps split parents until removed", "[trade][order_manager]")
{
    order_manager_t orders;
    REQUIRE(orders.find_split(10) == nullptr);

    place_order_t order;
    order.set_contract("rb1705");
    order.set_volume(-3);
    orders.add_split(split_order_t(10, order, std::weak_ptr<i::receptor_i>()));

    auto* split = orders.find_split(10);
    REQUIRE(split != nullptr);
    REQUIRE(split->parent_id() == 10);
    REQUIRE(split->order().volume() == -3);

    orders.remove_split(10);
    REQUIRE(orders.find_split(10) == nullptr);
}
