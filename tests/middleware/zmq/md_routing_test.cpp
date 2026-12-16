/*
 * Unit tests for ZMQ md routing and subscription encoding.
 */

#include <zmq/msg_t.h>

#include <ploutus/exchange/md_monitor_t.h>
#include <protobuf/subscription_t.pb.h>

#include <catch.hpp>
#include <atomic>

using namespace zmq;
using namespace ploutus::exchange;
using namespace ploutus::i;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using proto_msg_t = ploutus::protobuf::msg_t;

namespace
{
    void encode_instrs(const subscription_t& sub, std::vector<std::string>& instrs)
    {
        auto type = sub.data_type();
        std::string name = sub.name();
        if (type == static_cast<int>(md_t::L2_DATA_ALL))
        {
            instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_SNAPSHOT)));
            instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_BEST_ORDER)));
            instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_TRADE)));
            instrs.push_back(name + "." + std::to_string(static_cast<int>(md_t::L2_ORDER)));
        }
        else
        {
            instrs.push_back(name + "." + std::to_string(type));
        }
    }

    std::string instr_from_market_data(const market_data_t& market_data)
    {
        if (market_data.bid_size() > 5) return market_data.contract() + "." + std::to_string(static_cast<int>(md_t::L2_SNAPSHOT));

        if (market_data.has_l2_best_order()) return market_data.contract() + "." + std::to_string(static_cast<int>(md_t::L2_BEST_ORDER));

        if (market_data.has_l2_order()) return market_data.contract() + "." + std::to_string(static_cast<int>(md_t::L2_ORDER));

        if (market_data.has_l2_trade()) return market_data.contract() + "." + std::to_string(static_cast<int>(md_t::L2_TRADE));

        return market_data.contract() + "." + std::to_string(static_cast<int>(md_t::L1_SNAPSHOT));
    }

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

    class zmq_md_dispatch_harness_t final : public md_monitor_t
    {
        public:
            using md_monitor_t::register_receptor;
            using md_monitor_t::find_receptors;

            void on_market_data(const void* buf, size_t len)
            {
                std::shared_ptr<market_data_t> market_data(new market_data_t);
                std::string str(static_cast<const char*>(buf), len);
                REQUIRE(market_data->ParseFromString(str));

                const std::string instr = instr_from_market_data(*market_data);
                for (auto receptor : find_receptors(instr))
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

TEST_CASE("zmq subscription encodes L2_DATA_ALL into four instrument keys", "[zmq][middleware]")
{
    subscription_t sub;
    sub.set_name("rb1905");
    sub.set_data_type(static_cast<int>(md_t::L2_DATA_ALL));

    std::vector<std::string> instrs;
    encode_instrs(sub, instrs);
    REQUIRE(instrs.size() == 4);
    REQUIRE(instrs[0] == "rb1905.2");
    REQUIRE(instrs[1] == "rb1905.4");
    REQUIRE(instrs[2] == "rb1905.8");
    REQUIRE(instrs[3] == "rb1905.10");
}

TEST_CASE("zmq subscription encodes single data type", "[zmq][middleware]")
{
    subscription_t sub;
    sub.set_name("IF2506");
    sub.set_data_type(static_cast<int>(md_t::L1_SNAPSHOT));

    std::vector<std::string> instrs;
    encode_instrs(sub, instrs);
    REQUIRE(instrs.size() == 1);
    REQUIRE(instrs[0] == "IF2506.1");
}

TEST_CASE("zmq market data routes by derived instrument key", "[zmq][middleware]")
{
    zmq_md_dispatch_harness_t harness;
    auto receptor = std::make_shared<capture_receptor_t>();

    const std::string contract = "rb1905";
    harness.register_receptor(contract + ".1", receptor);

    market_data_t md = make_market_data(contract, 3500.0);

    std::string serialized;
    REQUIRE(md.SerializeToString(&serialized));
    harness.on_market_data(serialized.data(), serialized.size());

    REQUIRE(receptor->hit_count.load() == 1);
    REQUIRE(receptor->received.contract() == contract);
}

TEST_CASE("zmq market data routes L2 snapshot by bid depth", "[zmq][middleware]")
{
    zmq_md_dispatch_harness_t harness;
    auto receptor = std::make_shared<capture_receptor_t>();

    const std::string contract = "rb1905";
    harness.register_receptor(contract + ".2", receptor);

    market_data_t md = make_market_data(contract, 3500.0);
    for (int i = md.bid_size(); i < 6; ++i)
    {
        auto* bid = md.add_bid();
        bid->set_price(3500.0 - i);
        bid->set_volume(10 + i);
    }

    std::string serialized;
    REQUIRE(md.SerializeToString(&serialized));
    harness.on_market_data(serialized.data(), serialized.size());

    REQUIRE(receptor->hit_count.load() == 1);
    REQUIRE(instr_from_market_data(md) == contract + ".2");
}
