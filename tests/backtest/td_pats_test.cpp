/*
 * Unit tests for ploutus::exchange::td_pats_t.
 */

#include <ploutus/backtest/exchange/td_pats_t.h>
#include "types/market_data_t.h"
#include <protobuf/order_t.pb.h>

#include <catch.hpp>

#include <memory>
#include <vector>

using namespace ploutus;
using namespace ploutus::exchange;
using namespace ploutus::protobuf;
using namespace ploutus::i;
using namespace std;

using signal_md_t = ploutus::types::market_data_t;
using pb_md_t = ploutus::protobuf::market_data_t;

namespace
{
    static void init_signal_md(signal_md_t& md, const string& contract, double bid_px, double ask_px)
    {
        md.contract = contract;
        md.is_accept = true;
        md.bid[0].price = bid_px;
        md.bid[0].volume = 10;
        md.ask[0].price = ask_px;
        md.ask[0].volume = 10;
    }

    static pb_md_t make_pb_md(const string& contract, double bid_px, double ask_px)
    {
        pb_md_t md;
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(1000);
        auto bid = md.add_bid();
        bid->set_price(bid_px);
        bid->set_volume(10);
        auto ask = md.add_ask();
        ask->set_price(ask_px);
        ask->set_volume(10);
        return md;
    }

    class recording_receptor_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override final
            {
                REQUIRE(msg.type == msg_t::ORD_STS);
                results_.push_back(*static_cast<const order_result_t*>(msg.buf));
            }

            const vector<order_result_t>& results() const { return results_; }

            size_t count_status(order_result_t::status_t status) const
            {
                size_t count = 0;
                for (const auto& result : results_)
                {
                    if (result.status() == status) ++count;
                }
                return count;
            }

        private:
            vector<order_result_t> results_;
    };

    static void ack_market(td_pats_t& td, signal_md_t& md)
    {
        msg_t ack{msg_t::ACK_MKT, &md};
        td.recv(ack);
    }

    static void pub_market(td_pats_t& td, pb_md_t& md)
    {
        msg_t pub{msg_t::PUB_MKT, &md};
        td.recv(pub);
    }

    static void place_order(td_pats_t& td,
                          shared_ptr<recording_receptor_t> receptor,
                          const string& contract,
                          double price,
                          int64_t volume,
                          place_order_t::time_condition_t time_cond)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_price(price);
        order.set_volume(volume);
        order.set_time_condition(time_cond);
        order.set_timestamp(1);
        msg_t req{msg_t::PLC_ORD, &order};
        td.send(req, receptor);
    }

} // namespace

TEST_CASE("td_pats IOC fills immediately on order", "[exchange][td_pats]")
{
    auto td = make_shared<td_pats_t>(shared_ptr<sender_i>{});
    auto receptor = make_shared<recording_receptor_t>();
    signal_md_t md;
    init_signal_md(md, "rb1705", 2999.0, 3000.0);
    ack_market(*td, md);

    place_order(*td, receptor, "rb1705", 3000.0, 1, place_order_t::IOC);
    td->process_orders();

    REQUIRE(receptor->count_status(order_result_t::NEW) == 1);
    REQUIRE(receptor->count_status(order_result_t::ACCEPT) == 1);
    REQUIRE(receptor->count_status(order_result_t::FILLED) == 1);

    const auto& filled = receptor->results().back();
    REQUIRE(filled.done());
    REQUIRE(filled.filled_volume() == 1);
    REQUIRE(filled.remain_volume() == 0);
    REQUIRE(filled.target_px() == Approx(3000.0));
}

TEST_CASE("td_pats GFD does not duplicate FILLED on repeated PUB_MKT", "[exchange][td_pats]")
{
    auto td = make_shared<td_pats_t>(shared_ptr<sender_i>{});
    auto receptor = make_shared<recording_receptor_t>();
    signal_md_t md;
    init_signal_md(md, "rb1705", 2998.0, 3010.0);
    ack_market(*td, md);

    place_order(*td, receptor, "rb1705", 3000.0, 1, place_order_t::GFD);
    td->process_orders();
    REQUIRE(receptor->count_status(order_result_t::FILLED) == 0);

    auto pub_md = make_pb_md("rb1705", 2998.0, 3000.0);
    pub_market(*td, pub_md);
    td->process_orders();
    REQUIRE(receptor->count_status(order_result_t::FILLED) == 1);

    pub_market(*td, pub_md);
    td->process_orders();
    REQUIRE(receptor->count_status(order_result_t::FILLED) == 1);
}
