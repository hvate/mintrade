/*
 * Unit tests for strategy losswin_handler_t.
 */

#include "td_fake.h"
#include "config_fake.h"
#include "md/md_fake.h"
#include <types/market_data_t.h>
#include <protobuf/order_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include <pricer/strategy/order_handler_t.h>
#include <pricer/strategy/losswin_handler_t.h>


#include <queue>
#include <memory>
#include <catch.hpp>
#include <map>
#include <set>
#include <utility>
#include <chrono>
#include <future>
#include <functional>

using namespace std;
using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::pricer::strategy;

using fake_md_t = fake::md_exchange_t;
using fake_td_t = strategy::fake::td_exchange_t;

namespace
{
    class rejecter_t : public fake_td_t
    {
        public:
            rejecter_t(): fake_td_t{false}
            {
            }

            void send(msg_t& msg, shared_ptr<receptor_i> receptor)
            {
                if (reject_next_ && msg.type == msg_t::PLC_ORD)
                {
                    order_result_t result;
                    result.set_status(order_result_t::REJECT);
                    result.set_done(true);
                    result.set_reason(order_result_t::SELF_TRADE);
                    result.set_logical_id(static_cast<place_order_t*>(msg.buf)->logical_id());
                    const auto& order = *static_cast<place_order_t*>(msg.buf);
                    result.set_target_vo(order.volume());
                    result.set_target_px(order.price());
                    result.set_time_condition(order.time_condition());
                    result.set_local_id(rejection_id_--);
                    msg_t rsp = { msg_t::ORD_STS, &result };
                    receptor->recv(rsp);
                    reject_next_ = false;
                    return;
                }

                fake_td_t::send(msg, receptor);
            }

            void reject_next()
            {
                reject_next_ = true;
            }
        private:
            bool reject_next_ = false;
            uint64_t rejection_id_ = ~uint64_t{0};
    };

    // 每次下单 / 撤单时，从另一个线程去拿 losswin 的锁（stop_order 一个不存在的单只加锁就返回）。
    // 拿不到说明发单线程还持着 losswin 的锁：真实柜台在自己的锁里回调 NEW，就会形成锁序环。
    class probe_td_t : public fake_td_t
    {
        public:
            probe_td_t(): fake_td_t{false}
            {
            }

            void send(msg_t& msg, shared_ptr<receptor_i> receptor) override
            {
                if (probe_ && (msg.type == msg_t::PLC_ORD || msg.type == msg_t::ABT_ORD))
                {
                    ++sends_;
                    auto done = std::async(std::launch::async, probe_);
                    if (done.wait_for(std::chrono::seconds(2)) != std::future_status::ready) ++held_;

                    // std::async 的 future 析构会等线程结束；锁还被本线程持着时不能在这里等
                    pending_.push_back(std::move(done));
                }

                fake_td_t::send(msg, receptor);
            }

            std::function<void()> probe_;
            int sends_ = 0;
            int held_ = 0;
            std::vector<std::future<void>> pending_;
    };

    class test_t : public receptor_i
    {
        public:
            virtual void recv(const ploutus::protobuf::msg_t& msg) override
            {
                if (msg.type == msg_t::ORD_STS) results_.push(*static_cast<const order_result_t*>(msg.buf));
            }

            bool dequeue(order_result_t& result)
            {
                if (results_.size())
                {
                    result = results_.front();
                    results_.pop();
                    return true;
                }
                return false;
            }
        private:
            queue<order_result_t> results_;
    };

} // namespace

TEST_CASE("losswin handler test", "[losswin]")
{
    auto td = make_shared<fake_td_t>(false);
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm,
            td,
            fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 5;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);
    place_order_t place;
    order_result_t result;
    cancel_order_t abort;

    SECTION("place order")
    {
        // simple cancel
        auto id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto cancel_id = td->order_id(place.logical_id());
        REQUIRE(place.price() == 10);
        REQUIRE(place.volume() == 10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        REQUIRE(!test->dequeue(result));
        td->on_order(cancel_id, order_result_t::ACCEPT, 0, 0, 0, false);
        REQUIRE(!test->dequeue(result));

        losswin->stop_order(id);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == cancel_id);
        td->on_order(cancel_id, order_result_t::CANCEL, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::CANCEL);

        // simple reject
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto reject_id = td->order_id(place.logical_id());
        td->on_order(reject_id, order_result_t::REJECT, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::REJECT);
        REQUIRE(result.local_id() == id);

        // simple profit success
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto entry_id = td->order_id(place.logical_id());
        td->on_order(entry_id, order_result_t::ACCEPT, 0, 0, 0, false);
        td->on_order(entry_id, order_result_t::PARTIAL, 5, false);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(result.local_id() == id);
        REQUIRE(!result.done());
        REQUIRE(td->dequeue(place));
        const auto profit_a = td->order_id(place.logical_id());
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -5);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(entry_id, order_result_t::PARTIAL, 8, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.done());
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(td->dequeue(place));
        const auto profit_b = td->order_id(place.logical_id());
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -3);
        td->on_order(profit_a, order_result_t::ACCEPT, 0, false);
        td->on_order(profit_b, order_result_t::ACCEPT, 0, false);
        td->on_order(profit_a, order_result_t::FILLED, -5, true);
        td->on_order(profit_b, order_result_t::FILLED, -3, true);

        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));

        // simple profit partial done stopped.
        SECTION("simple profit terminate")
        {
            id = losswin->place_limit_order(0, 10, 10, 20, 5);
            REQUIRE(td->dequeue(place));
            const auto next_entry = td->order_id(place.logical_id());
            td->on_order(next_entry, order_result_t::ACCEPT, 0, false);
            td->on_order(next_entry, order_result_t::PARTIAL, 5, false);

            REQUIRE(test->dequeue(result));
            REQUIRE(result.status() == order_result_t::PARTIAL);
            REQUIRE(result.local_id() == id);
            REQUIRE(!result.done());
            REQUIRE(td->dequeue(place));
            const auto next_profit = td->order_id(place.logical_id());
            REQUIRE(place.price() == 20);
            REQUIRE(place.volume() == -5);
            REQUIRE(place.time_condition() == place_order_t::GFD);

            td->on_order(next_profit, order_result_t::ACCEPT, 0, false);
            losswin->terminate(5);

            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == next_entry);
            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == next_profit);

            td->on_order(next_entry, order_result_t::PARTIAL, 5, true);
            REQUIRE(test->dequeue(result));
            td->on_order(next_profit, order_result_t::CANCEL, 0, true);

            md.bid[0].price = 4.5;
            md.ask[0].price = 5.5;
            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            const auto term_a = td->order_id(place.logical_id());
            REQUIRE(place.volume() == -1);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            const auto term_b = td->order_id(place.logical_id());
            REQUIRE(place.volume() == -1);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            const auto term_c = td->order_id(place.logical_id());
            REQUIRE(place.volume() == -1);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            td->on_order(term_a, order_result_t::ACCEPT, 0, false);
            td->on_order(term_a, order_result_t::CANCEL, 0, -1, 0,  true);
            td->on_order(term_b, order_result_t::ACCEPT, 0, false);
            td->on_order(term_b, order_result_t::CANCEL, 0, -1, 0, true);
            td->on_order(term_c, order_result_t::ACCEPT, 0, false);
            td->on_order(term_c, order_result_t::CANCEL, 0, -1, 0, true);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -2);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -3);
            REQUIRE(place.price() == 0.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(!td->dequeue(place));
        }

        SECTION("simple profit partial done")
        {
            id = losswin->place_limit_order(0, 10, 10, 20, 5);
            REQUIRE(td->dequeue(place));
            const auto next_entry = td->order_id(place.logical_id());
            td->on_order(next_entry, order_result_t::ACCEPT, 0, false);
            td->on_order(next_entry, order_result_t::PARTIAL, 5, false);

            REQUIRE(test->dequeue(result));
            REQUIRE(result.status() == order_result_t::PARTIAL);
            REQUIRE(result.local_id() == id);
            REQUIRE(!result.done());
            REQUIRE(td->dequeue(place));
            const auto next_profit = td->order_id(place.logical_id());
            REQUIRE(place.price() == 20);
            REQUIRE(place.volume() == -5);
            REQUIRE(place.time_condition() == place_order_t::GFD);

            td->on_order(next_profit, order_result_t::ACCEPT, 0, false);
            td->on_order(next_profit, order_result_t::PARTIAL, -3, false);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(place));
            REQUIRE(!td->dequeue(abort));

            md.bid[0].price = 5;
            md.ask[0].price = 7;

            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(place));
            REQUIRE(!td->dequeue(abort));
            md.bid[0].price = 4.5;
            md.ask[0].price = 5.5;

            losswin->recv(msg);
            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == next_entry);
            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == next_profit);

            td->on_order(next_entry, order_result_t::PARTIAL, 5, true);
            REQUIRE(test->dequeue(result));
            REQUIRE(result.local_id() == id);
            REQUIRE(!td->dequeue(place));
            REQUIRE(!td->dequeue(abort));
            td->on_order(next_profit, order_result_t::PARTIAL, -3, true);
            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            const auto flat_a = td->order_id(place.logical_id());
            REQUIRE(place.price() == .5);
            REQUIRE(place.volume() == -2);
            REQUIRE(place.time_condition() == place_order_t::IOC);
            td->on_order(flat_a, order_result_t::ACCEPT, 0, false);
            td->on_order(flat_a, order_result_t::PARTIAL, -1, true);
            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            const auto flat_b = td->order_id(place.logical_id());
            REQUIRE(place.price() == .5);
            REQUIRE(place.volume() == -1);
            REQUIRE(place.time_condition() == place_order_t::IOC);
            td->on_order(flat_b, order_result_t::ACCEPT, 0, false);
            td->on_order(flat_b, order_result_t::FILLED, -1, true);
        }
    }

    SECTION("place win order")
    {
        auto id = losswin->place_win_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto profit_id = td->order_id(place.logical_id());
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(profit_id, order_result_t::ACCEPT, 0, false);
        td->on_order(profit_id, order_result_t::FILLED, -10, true);
        REQUIRE(!test->dequeue(result));
        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(!td->dequeue(place));
    }

    SECTION("place loss order")
    {
        losswin->place_loss_order(0, 10, 10, 5);
        REQUIRE(td->dequeue(place));
        const auto flat_a = td->order_id(place.logical_id());
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(flat_a, order_result_t::ACCEPT, 0, false);
        td->on_order(flat_a, order_result_t::PARTIAL, -6, true);
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        const auto flat_b = td->order_id(place.logical_id());
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -4);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(flat_b, order_result_t::ACCEPT, 0, false);
        td->on_order(flat_b, order_result_t::FILLED, -4, true);
    }
}

TEST_CASE("losswin handler test reject once", "[losswin_r]")
{
    auto td = make_shared<rejecter_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm,
            td,
            fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 5;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);
    place_order_t place;
    order_result_t result;
    cancel_order_t abort;

    SECTION("stop entry before self-trade retry")
    {
        // simple cancel
        td->reject_next();
        auto id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(!td->dequeue(place));
    }

    SECTION("retry after self-trade then cancel at stop price")
    {
        td->reject_next();
        auto id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 10;
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        const auto cancel_id = td->order_id(place.logical_id());
        REQUIRE(place.price() == 10);
        REQUIRE(place.volume() == 10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        REQUIRE(!test->dequeue(result));
        td->on_order(cancel_id, order_result_t::ACCEPT, 0, 0, 0, false);
        REQUIRE(!test->dequeue(result));

        losswin->stop_order(id);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == cancel_id);
        td->on_order(cancel_id, order_result_t::CANCEL, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::CANCEL);

        // simple reject
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto reject_id = td->order_id(place.logical_id());
        td->on_order(reject_id, order_result_t::REJECT, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::REJECT);
        REQUIRE(result.local_id() == id);

        // simple profit success
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto entry_id = td->order_id(place.logical_id());
        td->on_order(entry_id, order_result_t::ACCEPT, 0, 0, 0, false);
        td->reject_next();
        td->on_order(entry_id, order_result_t::PARTIAL, 5, false);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(result.local_id() == id);
        REQUIRE(!result.done());
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        const auto profit_a = td->order_id(place.logical_id());
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -5);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(entry_id, order_result_t::PARTIAL, 8, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.done());
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(td->dequeue(place));
        const auto profit_b = td->order_id(place.logical_id());
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -3);
        td->on_order(profit_a, order_result_t::ACCEPT, 0, false);
        td->on_order(profit_b, order_result_t::ACCEPT, 0, false);
        td->on_order(profit_a, order_result_t::FILLED, -5, true);
        td->on_order(profit_b, order_result_t::FILLED, -3, true);

        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));

        // simple profit partial done stopped.
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        const auto next_entry = td->order_id(place.logical_id());
        td->on_order(next_entry, order_result_t::ACCEPT, 0, false);
        td->on_order(next_entry, order_result_t::PARTIAL, 5, false);

        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(result.local_id() == id);
        REQUIRE(!result.done());
        REQUIRE(td->dequeue(place));
        const auto next_profit = td->order_id(place.logical_id());
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -5);
        REQUIRE(place.time_condition() == place_order_t::GFD);

        td->on_order(next_profit, order_result_t::ACCEPT, 0, false);
        td->on_order(next_profit, order_result_t::PARTIAL, -3, false);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));

        md.bid[0].price = 5;
        md.ask[0].price = 7;

        losswin->recv(msg);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));
        md.bid[0].price = 4.5;
        md.ask[0].price = 5.5;

        losswin->recv(msg);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == next_entry);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == next_profit);

        td->on_order(next_entry, order_result_t::PARTIAL, 5, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.local_id() == id);
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));
        td->on_order(next_profit, order_result_t::PARTIAL, -3, true);
        losswin->recv(msg);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(td->dequeue(place));
        const auto flat_a = td->order_id(place.logical_id());
        REQUIRE(place.price() == .5);
        REQUIRE(place.volume() == -2);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(flat_a, order_result_t::ACCEPT, 0, false);
        td->on_order(flat_a, order_result_t::PARTIAL, -1, true);
        losswin->recv(msg);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(td->dequeue(place));
        const auto flat_b = td->order_id(place.logical_id());
        REQUIRE(place.price() == .5);
        REQUIRE(place.volume() == -1);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(flat_b, order_result_t::ACCEPT, 0, false);
        td->on_order(flat_b, order_result_t::FILLED, -1, true);
    }

    SECTION("place win order")
    {
        td->reject_next();
        auto id = losswin->place_win_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 10;
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        const auto profit_id = td->order_id(place.logical_id());
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(profit_id, order_result_t::ACCEPT, 0, false);
        td->on_order(profit_id, order_result_t::FILLED, -10, true);
        REQUIRE(!test->dequeue(result));
        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(!td->dequeue(place));
    }

    SECTION("place win order & stop")
    {
        td->reject_next();
        auto id = losswin->place_win_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        losswin->stop_order(id);
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 10;
        losswin->recv(msg);
        // 止盈尚未发出时停止，仍需平掉已有仓位。
        REQUIRE(td->dequeue(place));
        REQUIRE(place.time_condition() == place_order_t::IOC);
        REQUIRE(place.volume() == -10);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
    }

    SECTION("place loss order")
    {
        td->reject_next();
        losswin->place_loss_order(0, 10, 10, 5);
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        const auto flat_a = td->order_id(place.logical_id());
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(flat_a, order_result_t::ACCEPT, 0, false);
        td->on_order(flat_a, order_result_t::PARTIAL, -6, true);
        td->reject_next();
        losswin->recv(msg);
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        const auto flat_b = td->order_id(place.logical_id());
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -4);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(flat_b, order_result_t::ACCEPT, 0, false);
        td->on_order(flat_b, order_result_t::FILLED, -4, true);
    }
}

namespace
{
    // 模拟经 Ts 下单：Ts 不转发 Td 的 NEW，策略收到的第一条回报就是 ACCEPT 或成交。
    class ts_without_new_t : public sender_i
    {
        public:
            void send(msg_t& msg, shared_ptr<receptor_i> receptor) override
            {
                if (msg.type == msg_t::PLC_ORD)
                {
                    const auto& order = *static_cast<place_order_t*>(msg.buf);
                    orders_[next_id_] = { order, receptor };
                    placed_.push(next_id_++);
                }
                else if (msg.type == msg_t::ABT_ORD)
                {
                    canceled_.push(static_cast<cancel_order_t*>(msg.buf)->local_id());
                }
            }

            uint64_t take_placed(place_order_t& order)
            {
                REQUIRE(!placed_.empty());
                const auto id = placed_.front();
                placed_.pop();
                order = orders_[id].first;
                return id;
            }

            bool has_placed() const { return !placed_.empty(); }

            bool take_canceled(uint64_t& id)
            {
                if (canceled_.empty()) return false;
                id = canceled_.front();
                canceled_.pop();
                return true;
            }

            void report(uint64_t id, order_result_t::status_t status, int64_t filled, double price, bool done,
                        order_result_t::reject_reason_t reason = order_result_t::NO_ERROR)
            {
                const auto& order = orders_[id].first;
                order_result_t result;
                result.set_local_id(id);
                result.set_logical_id(order.logical_id());
                result.set_contract(order.contract());
                result.set_status(status);
                result.set_reason(reason);
                result.set_target_px(order.price());
                result.set_target_vo(order.volume());
                result.set_time_condition(order.time_condition());
                result.set_filled_volume(filled);
                result.set_cancel_volume(done ? order.volume() - filled : 0);
                result.set_remain_volume(done ? 0 : order.volume() - filled);
                result.set_avg_filled_px(price);
                result.set_price(price);
                result.set_done(done);
                msg_t msg{ msg_t::ORD_STS, &result };
                orders_[id].second->recv(msg);
            }

        private:
            uint64_t next_id_ = 1001;
            map<uint64_t, pair<place_order_t, shared_ptr<receptor_i>>> orders_;
            queue<uint64_t> placed_;
            queue<uint64_t> canceled_;
    };
} // namespace

TEST_CASE("losswin handler binds orders when Ts does not forward NEW", "[losswin]")
{
    auto ts = make_shared<ts_without_new_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 10;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);

    place_order_t place;
    const auto lid = losswin->place_limit_order(0, 10, 10, 20, 5);
    const auto base_id = ts->take_placed(place);
    REQUIRE(place.volume() == 10);

    // 第一条回报就是 ACCEPT：据此绑定主单
    ts->report(base_id, order_result_t::ACCEPT, 0, 0, false);

    // 部分成交后补出止盈腿
    ts->report(base_id, order_result_t::PARTIAL, 4, 10, false);
    order_result_t result;
    REQUIRE(test->dequeue(result));
    REQUIRE(result.local_id() == lid);
    REQUIRE(ts->has_placed());
    const auto profit_id = ts->take_placed(place);
    REQUIRE(place.price() == 20);
    REQUIRE(place.volume() == -4);

    // 止盈腿第一条回报同样没有 NEW；stop_order 必须同时撤掉主单与止盈腿
    ts->report(profit_id, order_result_t::ACCEPT, 0, 0, false);
    losswin->stop_order(lid);
    uint64_t canceled = 0;
    std::set<uint64_t> canceled_ids;
    while (ts->take_canceled(canceled))
    {
        canceled_ids.insert(canceled);
    }
    const std::set<uint64_t> expected{ base_id, profit_id };
    REQUIRE(canceled_ids == expected);
}

// Ts 本地风控拒单不等柜台，后发单的拒单会越过先发单的柜台确认先到；按先后绑定就会把先发单的回报绑到后发单的 bracket 上
TEST_CASE("losswin handler binds reports by logical_id when they arrive out of order", "[losswin]")
{
    auto ts = make_shared<ts_without_new_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 10;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);

    place_order_t place;
    const auto first_lid = losswin->place_limit_order(0, 10, 10, 20, 5);
    const auto first_id = ts->take_placed(place);
    const auto first_logical = place.logical_id();
    const auto second_lid = losswin->place_limit_order(0, 6, 9, 19, 4);
    const auto second_id = ts->take_placed(place);
    REQUIRE(first_logical > 0);
    REQUIRE(place.logical_id() != first_logical);

    // 后发单先被拒（不在风控拒单名单里的原因，走第一条回报绑定）
    ts->report(second_id, order_result_t::REJECT, 0, 0, true, order_result_t::EXCEED_ORDER_LIMIT);
    order_result_t result;
    while (test->dequeue(result)) REQUIRE(result.local_id() != first_lid);

    // 先发单随后部分成交：要按它自己的 bracket 补止盈腿
    ts->report(first_id, order_result_t::PARTIAL, 4, 10, false);
    bool saw_first = false;
    while (test->dequeue(result))
    {
        REQUIRE(result.local_id() != second_lid);
        saw_first = saw_first || result.local_id() == first_lid;
    }
    REQUIRE(saw_first);
    REQUIRE(ts->has_placed());
    ts->take_placed(place);
    REQUIRE(place.price() == 20);
    REQUIRE(place.volume() == -4);
}

TEST_CASE("get_losswin keeps one instance per order handler and key", "[losswin]")
{
    fake::config_t::init_conf();
    auto td = make_shared<fake_td_t>(false);
    auto fake_md = make_shared<fake_md_t>();
    auto make_handler = [&]()
    {
        shared_ptr<position_monitor_t> pm(new position_monitor_t("rb1705", "fixed", 0.02, 2, 3));
        return make_shared<order_handler_t>("rb1705", "rb log", 2, pm, td, fake_md);
    };
    auto handler_a = make_handler();
    auto handler_b = make_handler();

    auto a1 = losswin_handler_t::get_losswin("s", handler_a);
    auto a2 = losswin_handler_t::get_losswin("s", handler_a);
    auto b1 = losswin_handler_t::get_losswin("s", handler_b);

    REQUIRE(a1 == a2);
    REQUIRE(a1 != b1);
    REQUIRE(a1->get_order_handler() == handler_a);
    REQUIRE(b1->get_order_handler() == handler_b);
}

TEST_CASE("losswin handler does not hold its lock while sending orders", "[losswin]")
{
    auto td = make_shared<probe_td_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, td, fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);
    td->probe_ = [losswin]() { losswin->stop_order(999999); };

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 10;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);

    place_order_t place;
    cancel_order_t abort;

    // 主单
    losswin->place_limit_order(0, 10, 10, 20, 5);
    REQUIRE(td->dequeue(place));
    const auto entry_id = td->order_id(place.logical_id());
    td->on_order(entry_id, order_result_t::ACCEPT, 0, 0, 0, false);

    // 成交回报里补止盈腿（不在 handle_result 的锁里下单）
    td->on_order(entry_id, order_result_t::PARTIAL, 4, false);
    REQUIRE(td->dequeue(place));
    const auto profit_id = td->order_id(place.logical_id());
    REQUIRE(place.price() == 20);
    REQUIRE(place.volume() == -4);
    td->on_order(profit_id, order_result_t::ACCEPT, 0, false);

    // 行情跌破止损价：handle_market 撤主单和止盈腿（不在 PUB_MKT 的锁里撤单）
    md.bid[0].price = md.ask[0].price = 4;
    losswin->recv(msg);
    std::set<uint64_t> canceled;
    while (td->dequeue(abort))
    {
        canceled.insert(abort.local_id());
    }
    REQUIRE((canceled == std::set<uint64_t>{ entry_id, profit_id }));

    // 撤完后补平仓单（下一笔行情时发出）
    td->on_order(profit_id, order_result_t::CANCEL, 0, 0, 0, true);
    td->on_order(entry_id, order_result_t::PARTIAL, 4, 6, 10, true);
    losswin->recv(msg);
    REQUIRE(td->dequeue(place));
    const auto flat_id = td->order_id(place.logical_id());
    REQUIRE(place.volume() == -4);
    td->on_order(flat_id, order_result_t::ACCEPT, 0, 0, 0, false);

    // 新开一单后 terminate：撤单也在锁外
    losswin->place_limit_order(0, 10, 3, 20, 1);
    REQUIRE(td->dequeue(place));
    const auto next_entry = td->order_id(place.logical_id());
    td->on_order(next_entry, order_result_t::ACCEPT, 0, 0, 0, false);
    losswin->terminate(1);
    REQUIRE(td->dequeue(abort));
    REQUIRE(abort.local_id() == next_entry);

    for (auto& done : td->pending_)
    {
        done.wait();
    }

    REQUIRE(td->sends_ >= 7);
    REQUIRE(td->held_ == 0);
}

TEST_CASE("losswin keeps the role and signed volume across late reports", "[losswin]")
{
    auto ts = make_shared<ts_without_new_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 10;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);

    place_order_t place;
    uint64_t canceled = 0;
    SECTION("stop price before first partial cancels the entry exactly once")
    {
        const auto lid = losswin->place_limit_order(0, 10, 10, 20, 5);
        const auto entry = ts->take_placed(place);
        REQUIRE(lid != entry);
        md.bid[0].price = md.ask[0].price = 5;
        losswin->recv(msg);
        ts->report(entry, order_result_t::PARTIAL, 3, 10, false);
        REQUIRE(ts->take_canceled(canceled));
        REQUIRE(canceled == entry);
        REQUIRE(!ts->take_canceled(canceled));
        REQUIRE(!ts->has_placed());
        ts->report(entry, order_result_t::PARTIAL, 4, 10, true);
        losswin->recv(msg);
        ts->take_placed(place);
        REQUIRE(place.volume() == -4);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        REQUIRE(!ts->has_placed());
    }

    SECTION("manual stop before first terminal fill does not post profit or cancel")
    {
        const auto lid = losswin->place_limit_order(0, -3, 10, 5, 15);
        const auto entry = ts->take_placed(place);
        losswin->stop_order(lid);
        ts->report(entry, order_result_t::FILLED, -3, 10, true);
        REQUIRE(!ts->take_canceled(canceled));
        REQUIRE(!ts->has_placed());
        losswin->recv(msg);
        ts->take_placed(place);
        REQUIRE(place.volume() == 3);
        REQUIRE(place.time_condition() == place_order_t::IOC);
    }

    SECTION("a pending sell profit does not trigger its own stop")
    {
        losswin->place_win_order(0, 3, 10, 20, 5);
        const auto profit = ts->take_placed(place);
        losswin->recv(msg);
        ts->report(profit, order_result_t::ACCEPT, 0, 0, false);
        REQUIRE(!ts->take_canceled(canceled));
        REQUIRE(!ts->has_placed());
    }

    SECTION("NEW is too early to cancel")
    {
        const auto lid = losswin->place_limit_order(0, 3, 10, 20, 5);
        const auto entry = ts->take_placed(place);
        ts->report(entry, order_result_t::NEW, 0, 0, false);
        losswin->stop_order(lid);
        REQUIRE(!ts->take_canceled(canceled));
        ts->report(entry, order_result_t::ACCEPT, 0, 0, false);
        REQUIRE(ts->take_canceled(canceled));
        REQUIRE(canceled == entry);
        REQUIRE(!ts->take_canceled(canceled));
    }

    SECTION("termination covers late entry fills and retries the signed residual only")
    {
        losswin->place_limit_order(0, 7, 10, 20, 5);
        const auto entry = ts->take_placed(place);
        losswin->terminate(0);
        losswin->recv(msg);
        ts->report(entry, order_result_t::FILLED, 7, 10, true);
        REQUIRE(!ts->has_placed());
        losswin->recv(msg);
        const auto term = ts->take_placed(place);
        REQUIRE(place.volume() == -7);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        losswin->recv(msg);
        ts->report(term, order_result_t::ACCEPT, 0, 0, false);
        REQUIRE(!ts->take_canceled(canceled));
        REQUIRE(!ts->has_placed());
        ts->report(term, order_result_t::PARTIAL, -4, 10, true);
        for (int i = 0; i < 3; ++i)
        {
            losswin->recv(msg);
            const auto retry = ts->take_placed(place);
            REQUIRE(place.volume() == -3);
            REQUIRE(!ts->has_placed());
            if (i == 0)
                ts->report(retry, order_result_t::REJECT, 0, 0, true, order_result_t::SELF_TRADE);
            else
                ts->report(retry, order_result_t::CANCEL, 0, 0, true);
        }
        losswin->recv(msg);
        REQUIRE(!ts->has_placed());
    }

    SECTION("termination retries after a send was blocked before reaching the counter")
    {
        losswin->place_limit_order(0, 6, 10, 20, 5);
        const auto entry = ts->take_placed(place);
        losswin->terminate(1);
        ts->report(entry, order_result_t::FILLED, 6, 10, true);
        td_session_t session;
        msg_t state{msg_t::TD_SESSION, &session};
        session.set_state(td_session_t::DISCONNECTED);
        poh->recv(state);
        losswin->recv(msg);
        REQUIRE(!ts->has_placed());
        session.set_state(td_session_t::LOGGED_IN);
        poh->recv(state);
        losswin->recv(msg);
        const auto term = ts->take_placed(place);
        REQUIRE(place.volume() == -6);
        ts->report(term, order_result_t::FILLED, -6, 10, true);
        losswin->recv(msg);
        REQUIRE(!ts->has_placed());
    }

    SECTION("a backward cumulative fill cannot trigger a second exit")
    {
        losswin->place_limit_order(0, 6, 10, 20, 5);
        const auto entry = ts->take_placed(place);
        losswin->terminate(1);
        ts->report(entry, order_result_t::FILLED, 6, 10, true);
        losswin->recv(msg);
        const auto term = ts->take_placed(place);
        ts->report(term, order_result_t::PARTIAL, -3, 10, false);
        ts->report(term, order_result_t::CANCEL, 0, 0, true);
        losswin->recv(msg);
        REQUIRE(!ts->has_placed());
    }
}
