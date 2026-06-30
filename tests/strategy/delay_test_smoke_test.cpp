/*
 * Smoke tests for pricer::strategy::delay_test_t.
 */

#include "config_fake.h"
#include "regression_fixture.h"
#include "strategy/td_fake.h"

#include <ploutus/pricer/strategy/delay_test_t.h>
#include <ploutus/utils/symbol_parser_t.h>
#include <protobuf/subscription_t.pb.h>

#include <catch.hpp>
#include <memory>
#include <stdexcept>

using namespace ploutus::pricer::strategy;
using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace regression_test;
using fake::config_t;
using fake_td_t = strategy::fake::td_exchange_t;

namespace
{
    class delay_test_ss_fake_t final : public sender_i
    {
        public:
            void send(msg_t& msg, std::shared_ptr<receptor_i> receptor) override
            {
                if (msg.type == msg_t::SUB_SYM)
                {
                    auto& sub = *static_cast<subscription_t*>(msg.buf);
                    subscription_result_t result;
                    result.set_name(sub.name());
                    result.set_is_accept(true);
                    receptor->recv(msg_t{msg_t::ACK_MKT, &result});
                }
                else if (msg.type == msg_t::UNS_SYM)
                {
                    // stop_test unsubscribe; no-op for smoke
                }
                else
                {
                    throw std::runtime_error("unexpected msg in delay_test_ss_fake_t");
                }
            }
    };

    void drive_pub_mkt(delay_test_t& tester, double bid, double ask, uint64_t exchange_ns)
    {
        market_data_t md;
        fill_pb_md(md, ploutus::utils::symbol_parser_t::get_contract("rb"), bid, ask, exchange_ns);
        tester.recv(msg_t{msg_t::PUB_MKT, &md});
    }

} // namespace

TEST_CASE("delay_test_t smoke construct", "[delay_test][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<delay_test_ss_fake_t>();
    auto tester = delay_test_t::new_delay_tester(td, ss, "rb", 0, 1, 1, 10);

    REQUIRE(tester != nullptr);
    tester->subscribe_symbol("rb");
}

TEST_CASE("delay_test_t pub mkt places ioc order", "[delay_test][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<delay_test_ss_fake_t>();
    auto tester = delay_test_t::new_delay_tester(td, ss, "rb", 0, 1, 1, 10);
    tester->subscribe_symbol("rb");

    const uint64_t t = session_exchange_ns(9, 30, 0);
    drive_pub_mkt(*tester, 3200.0, 3210.0, t);

    place_order_t place;
    REQUIRE(td->dequeue(place));
    REQUIRE(place.contract() == "rb1705");
    REQUIRE(place.time_condition() == place_order_t::IOC);
    REQUIRE(place.volume() == -1);

    const double last = 3205.0;
    const double ticksize = ploutus::utils::symbol_parser_t::get_ticksize("rb");
    REQUIRE(place.price() == Approx(last + 10.0 * ticksize));

    // total_ticks_ exhausted on prior tick; next PUB_MKT triggers stop_test (UNS_SYM)
    drive_pub_mkt(*tester, 3200.0, 3210.0, t + 1000000ULL);
    REQUIRE_FALSE(td->dequeue(place));
}
