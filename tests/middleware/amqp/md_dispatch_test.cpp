/*
 * Unit tests for AMQP md exchange dispatch routing.
 */

#include <amqp/channel_t.h>
#include <ploutus/exchange/md_monitor_t.h>

#include <atomic>

#include <catch.hpp>

using namespace amqp;
using namespace ploutus::exchange;
using namespace ploutus::i;
using ploutus::protobuf::market_data_t;
using proto_msg_t = ploutus::protobuf::msg_t;

namespace
{
    class capture_receptor_t final : public receptor_i
    {
        public:
            void recv(const proto_msg_t& msg) override
            {
                REQUIRE(msg.type == proto_msg_t::PUB_MKT);
                received = *static_cast<const market_data_t*>(msg.buf);
                hit_count.fetch_add(1);
            }

            market_data_t received;
            std::atomic<int> hit_count{0};
    };

    class amqp_md_dispatch_harness_t final : public md_monitor_t
    {
        public:
            using md_monitor_t::register_receptor;
            using md_monitor_t::find_receptors;

            void consume_amqp_body(const void* content, size_t len)
            {
                std::string data(static_cast<const char*>(content), len);
                std::shared_ptr<market_data_t> market_data(new market_data_t);
                REQUIRE(market_data->ParseFromString(data));
                for (auto receptor : find_receptors(market_data->contract()))
                {
                    proto_msg_t msg = { proto_msg_t::PUB_MKT, market_data.get() };
                    receptor->recv(msg);
                }
            }
    };

    market_data_t make_market_data(const std::string& contract, double last_price)
    {
        market_data_t md;
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(1000);
        md.mutable_timestamps()->set_dataserver(2000);
        md.set_lastprice(last_price);
        md.set_volume(100);
        md.set_turnover(last_price * 100);
        auto bid = md.add_bid();
        bid->set_price(last_price - 1.0);
        bid->set_volume(10);
        auto ask = md.add_ask();
        ask->set_price(last_price + 1.0);
        ask->set_volume(10);
        return md;
    }

} // namespace

TEST_CASE("amqp channel exchange constants", "[amqp][middleware]")
{
    REQUIRE(std::string(channel_t::AMQ_DIRECT) == "amq.direct");
    REQUIRE(std::string(channel_t::AMQ_TOPIC) == "amq.topic");
}

TEST_CASE("amqp md_exchange dispatch routes by contract", "[amqp][middleware]")
{
    amqp_md_dispatch_harness_t harness;
    auto receptor = std::make_shared<capture_receptor_t>();

    const std::string contract = "rb1905";
    harness.register_receptor(contract, receptor);

    market_data_t md = make_market_data(contract, 3500.0);
    std::string serialized;
    REQUIRE(md.SerializeToString(&serialized));

    harness.consume_amqp_body(serialized.data(), serialized.size());
    REQUIRE(receptor->hit_count.load() == 1);
    REQUIRE(receptor->received.contract() == contract);
    REQUIRE(receptor->received.lastprice() == Approx(3500.0));
}

TEST_CASE("amqp md_exchange dispatch ignores unregistered contracts", "[amqp][middleware]")
{
    amqp_md_dispatch_harness_t harness;
    auto receptor = std::make_shared<capture_receptor_t>();
    harness.register_receptor("rb1905", receptor);

    market_data_t md = make_market_data("IF2506", 4000.0);
    std::string serialized;
    REQUIRE(md.SerializeToString(&serialized));

    harness.consume_amqp_body(serialized.data(), serialized.size());
    REQUIRE(receptor->hit_count.load() == 0);
}

TEST_CASE("amqp md_exchange dispatch fans out to multiple receptors", "[amqp][middleware]")
{
    amqp_md_dispatch_harness_t harness;
    auto receptor_a = std::make_shared<capture_receptor_t>();
    auto receptor_b = std::make_shared<capture_receptor_t>();

    const std::string contract = "rb1905";
    harness.register_receptor(contract, receptor_a);
    harness.register_receptor(contract, receptor_b);

    market_data_t md = make_market_data(contract, 3600.0);
    std::string serialized;
    REQUIRE(md.SerializeToString(&serialized));
    harness.consume_amqp_body(serialized.data(), serialized.size());

    REQUIRE(receptor_a->hit_count.load() == 1);
    REQUIRE(receptor_b->hit_count.load() == 1);
}
