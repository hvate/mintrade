/*
 * 2026 Hvate
 * All rights reserved.
 *
 * broker_t 实现 — 组装限价 NewOrderSingle（买卖方向、开平），按 ExecutionReport 通知 client。
 */

#include "broker_t.h"
#include "fix/single_general_order_handling/new_order_single_t.h"
#include "fix/single_general_order_handling/execution_report_t.h"

#include <assert.h>

using namespace ploutus::pricer;

using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::fix::types::qty_t;
using ploutus::fix::types::side_t;
using ploutus::fix::types::price_t;
using ploutus::fix::types::string_t;
using ploutus::time::calendar_time_t;
using ploutus::fix::types::msg_type_t;
using ploutus::fix::types::ord_type_t;
using ploutus::fix::types::exec_type_t;
using ploutus::fix::types::ord_status_t;
using ploutus::fix::types::utc_timestamp_t;
using ploutus::fix::types::position_effect_t;
using ploutus::fix::single_general_order_handling::new_order_single_t;
using ploutus::fix::single_general_order_handling::execution_report_t;

broker_t::broker_t(std::weak_ptr<ploutus::i::sender_i> trader, const std::string& instrument)
  : trader_(trader), instrument_(instrument), cl_ord_(0)
{
}

broker_t::~broker_t()
{
}

static inline std::shared_ptr<new_order_single_t> _new_order(const std::string& instrument, const uint64_t& cl_ord, const double& price, const uint64_t& volume, const calendar_time_t& time)
{
    std::shared_ptr<new_order_single_t> order(new new_order_single_t);
    order->cl_ord_id() = std::to_string(cl_ord);
    order->instrument().symbol().reset(new string_t(instrument));
    order->ord_type() = ord_type_t::LIMIT;
    order->price().reset(new price_t(price));
    order->order_qty_data().order_qty().reset(new qty_t(static_cast<double>(volume)));
    order->transact_time() = utc_timestamp_t(time);
    return order;
}

static inline void _put_order(std::weak_ptr<sender_i> trader_wptr, std::shared_ptr<new_order_single_t> order, std::shared_ptr<receptor_i> receptor)
{
    if (auto trade = trader_wptr.lock()) trade->send(order, receptor);
}

void broker_t::open(const double& price, const uint64_t& volume, const int& to_position, const calendar_time_t& time)
{
    auto order = _new_order(instrument_, cl_ord_++, price, volume, time);
    assert(to_position != 0);
    order->side() = to_position > 0 ? side_t::BUY : side_t::SELL;
    order->position_effect().reset(new position_effect_t(position_effect_t::OPEN));
    _put_order(trader_, order, shared_from_this());
}

void broker_t::close(const double& price, const uint64_t& volume, const int& from_position, const calendar_time_t& time)
{
    auto order = _new_order(instrument_, cl_ord_++, price, volume, time);
    assert(from_position != 0);
    order->side() = from_position > 0 ? side_t::SELL : side_t::BUY;
    order->position_effect().reset(new position_effect_t(position_effect_t::CLOSE_TODAY));
    _put_order(trader_, order, shared_from_this());
}

static inline void _notify_client(std::weak_ptr<broker_t::client_i> client_wptr, bool succeed, const int& position, const double& price, const calendar_time_t& time)
{
    if (auto client = client_wptr.lock()) client->notify_result(succeed, position, price, time);
}

static inline int _to_position(const position_effect_t& pe, const side_t& s)
{
    if (pe == position_effect_t::OPEN)
    {
        switch (s)
        {
            case side_t::BUY:
                return 1;

            case side_t::SELL:
                return -1;

            default:
                break;
        }
    }

    // CLOSE / CLOSE_TODAY / CLOSE_YESTERDAY → 反向
    if (pe == position_effect_t::CLOSE || pe == position_effect_t::CLOSE_TODAY)
    {
        switch (s)
        {
            case side_t::BUY:
                return 1;

            case side_t::SELL:
                return -1;

            default:
                break;
        }
    }
    return 0;
}

void broker_t::recv(std::shared_ptr<ploutus::fix::message_i> rsp)
{
    assert(rsp->msg_type() == msg_type_t::EXECUTION_REPORT);
    const auto& rpt = static_cast<const execution_report_t&>(*rsp);
    switch (rpt.exec_type())
    {
        case exec_type_t::REJECTED:
            assert(rpt.ord_status() == ord_status_t::REJECTED);
            _notify_client(client_, false, 0, 0, calendar_time_t());
            break;

        case exec_type_t::TRADE:
            assert(rpt.ord_status() == ord_status_t::FILLED);
            _notify_client(client_, true, to_position(*rpt.position_effect(), rpt.side()), *rpt.last_px(), calendar_time_t(*rpt.transact_time()));
            break;

        default:
            assert(rpt.exec_type() == exec_type_t::NEW);
            assert(rpt.ord_status() == ord_status_t::NEW);
            break;
    }
}
