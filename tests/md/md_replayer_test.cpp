/*
 * Unit tests for ploutus::exchange::md_replayer_t.
 */

#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/utils/endian_t.h>
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>

#include <catch.hpp>

#include <boost/filesystem.hpp>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace ploutus;
using namespace ploutus::exchange;
using namespace ploutus::protobuf;
using namespace ploutus::i;
using namespace std;

namespace
{
    static market_data_t make_tick(const string& contract, double last_price, int64_t exchange_ts)
    {
        market_data_t md;
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(exchange_ts);
        md.mutable_timestamps()->set_dataserver(exchange_ts + 1);
        md.set_lastprice(last_price);
        md.set_volume(100);
        auto bid = md.add_bid();
        bid->set_price(last_price - 1.0);
        bid->set_volume(10);
        auto ask = md.add_ask();
        ask->set_price(last_price + 1.0);
        ask->set_volume(10);
        return md;
    }

    static boost::filesystem::path write_replay_file(const vector<market_data_t>& ticks)
    {
        auto path = boost::filesystem::temp_directory_path()
            / boost::filesystem::unique_path("md_replayer_test-%%%%-%%%%.new");
        ofstream ofs(path.string(), ios::binary);
        REQUIRE(ofs.good());
        for (const auto& tick : ticks)
        {
            string data;
            REQUIRE(tick.SerializeToString(&data));
            uint32_t size = static_cast<uint32_t>(data.size());
            ploutus::endian::native_to_little_inplace(size);
            ofs.write(reinterpret_cast<const char*>(&size), sizeof(size));
            ofs.write(data.data(), static_cast<streamsize>(data.size()));
        }
        ofs.close();
        return path;
    }

    class step_receptor_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override final
            {
                if (msg.type == msg_t::ACK_MKT)
                {
                    auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                    acks_.push_back(result.name());
                }
                else if (msg.type == msg_t::PUB_MKT)
                {
                    auto& md = *static_cast<const market_data_t*>(msg.buf);
                    pub_contracts_.push_back(md.contract());
                    pub_prices_.push_back(md.lastprice());
                }
                else
                {
                    REQUIRE(false);
                }
            }

            const vector<string>& acks() const { return acks_; }
            const vector<string>& pub_contracts() const { return pub_contracts_; }
            const vector<double>& pub_prices() const { return pub_prices_; }

        private:
            vector<string> acks_;
            vector<string> pub_contracts_;
            vector<double> pub_prices_;
    };

    static void subscribe(md_replayer_t& replayer,
                          shared_ptr<step_receptor_t> receptor,
                          const string& contract)
    {
        subscription_t sub;
        sub.set_name(contract);
        msg_t req{msg_t::SUB_MKT, &sub};
        replayer.send(req, receptor);
    }

} // namespace

TEST_CASE("md_replayer SUB_MKT then ACK then PUB_MKT step-through", "[exchange][md_replayer]")
{
    auto replay_path = write_replay_file({
        make_tick("rb1705", 3000.0, 1000),
        make_tick("rb1705", 3001.0, 2000),
    });
    vector<boost::filesystem::path> files{replay_path};
    md_replayer_t replayer(files);
    auto receptor = make_shared<step_receptor_t>();

    subscribe(replayer, receptor, "rb1705");
    REQUIRE(receptor->acks().empty());
    REQUIRE(receptor->pub_contracts().empty());

    REQUIRE(replayer.run(1) == 1);
    REQUIRE(receptor->acks().size() == 1);
    REQUIRE(receptor->acks().front() == "rb1705");
    REQUIRE(receptor->pub_contracts().size() == 1);
    REQUIRE(receptor->pub_contracts().front() == "rb1705");
    REQUIRE(receptor->pub_prices().front() == Approx(3000.0));

    REQUIRE(replayer.run(1) == 1);
    REQUIRE(receptor->acks().size() == 1);
    REQUIRE(receptor->pub_contracts().size() == 2);
    REQUIRE(receptor->pub_prices().back() == Approx(3001.0));

    boost::filesystem::remove(replay_path);
}
