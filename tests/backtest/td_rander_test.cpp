/*
 * Unit tests for ploutus::exchange::td_rander_t.
 */

#include <protobuf/order_t.pb.h>
#include <ploutus/backtest/exchange/td_rander_t.h>


#include <memory>
#include <vector>
#include <algorithm>
#include <catch.hpp>

using namespace std;
using namespace ploutus;
using namespace ploutus::i;
using namespace ploutus::exchange;
using namespace ploutus::protobuf;

namespace
{
    class recording_receptor_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override final
            {
                REQUIRE(msg.type == msg_t::ORD_STS);
                results_.push_back(*static_cast<const order_result_t*>(msg.buf));
            }

            const vector<order_result_t>& results() const { return results_; }

            order_result_t::status_t final_status() const
            {
                REQUIRE(!results_.empty());
                return results_.back().status();
            }

            size_t count_final_status(order_result_t::status_t status) const
            {
                size_t count = 0;
                for (const auto& result : results_)
                {
                    if (result.done() && result.status() == status)
                    {
                        ++count;
                    }
                }
                return count;
            }

        private:
            vector<order_result_t> results_;
    };

    static void place_order(td_rander_t& td,
                            shared_ptr<recording_receptor_t> receptor,
                            const string& contract,
                            double price,
                            int64_t volume)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_price(price);
        order.set_volume(volume);
        order.set_time_condition(place_order_t::GFD);
        msg_t req{msg_t::PLC_ORD, &order};
        td.send(req, receptor);
    }

    static vector<order_result_t::status_t> collect_final_statuses(unsigned int seed, double pass, double reject = 0)
    {
        td_rander_t rander(seed, pass, reject);
        auto receptor = make_shared<recording_receptor_t>();
        for (int i = 0; i < 20; ++i)
        {
            place_order(rander, receptor, "rb1705", 3000.0 + i, 1);
        }
        vector<order_result_t::status_t> statuses;
        for (const auto& result : receptor->results())
        {
            if (result.done())
            {
                statuses.push_back(result.status());
            }
        }
        return statuses;
    }

} // namespace

TEST_CASE("td_rander pass_rate 1 always fills", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    place_order(td, receptor, "rb1705", 3000.0, 1);

    REQUIRE(receptor->count_final_status(order_result_t::FILLED) == 1);
    REQUIRE(receptor->count_final_status(order_result_t::CANCEL) == 0);
    REQUIRE(receptor->final_status() == order_result_t::FILLED);
}

TEST_CASE("td_rander pass_rate 0 always cancels", "[exchange][td_rander]")
{
    td_rander_t td(12345, 0.0);
    auto receptor = make_shared<recording_receptor_t>();
    place_order(td, receptor, "rb1705", 3000.0, 1);

    REQUIRE(receptor->count_final_status(order_result_t::CANCEL) == 1);
    REQUIRE(receptor->count_final_status(order_result_t::FILLED) == 0);
    REQUIRE(receptor->final_status() == order_result_t::CANCEL);
}

TEST_CASE("td_rander pass_rate sequence is reproducible for fixed seed", "[exchange][td_rander]")
{
    const unsigned int seed = 424242;
    const double pass = 0.5;
    auto first = collect_final_statuses(seed, pass);
    auto second = collect_final_statuses(seed, pass);

    REQUIRE(first.size() == 20);
    REQUIRE(second == first);
    REQUIRE(count(first.begin(), first.end(), order_result_t::FILLED) > 0);
    REQUIRE(count(first.begin(), first.end(), order_result_t::CANCEL) > 0);
}

TEST_CASE("td_rander reject rate 1 rejects every order with consistent volumes", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    place_order(td, receptor, "rb1705", 3000.0, -3);

    const auto& results = receptor->results();
    REQUIRE(results.size() == 2);   // NEW → REJECT，没有 ACCEPT
    REQUIRE(results[0].status() == order_result_t::NEW);
    const auto& rejected = results[1];
    REQUIRE(rejected.status() == order_result_t::REJECT);
    REQUIRE(rejected.done());
    REQUIRE(rejected.target_vo() == -3);
    REQUIRE(rejected.filled_volume() == 0);
    REQUIRE(rejected.cancel_volume() == -3);
    REQUIRE(rejected.remain_volume() == 0);
}

TEST_CASE("td_rander mixes rejects, cancels and fills reproducibly", "[exchange][td_rander]")
{
    const auto first = collect_final_statuses(777, 0.7, 0.3);
    REQUIRE(first == collect_final_statuses(777, 0.7, 0.3));
    REQUIRE(first.size() == 20);
    REQUIRE(count(first.begin(), first.end(), order_result_t::REJECT) > 0);
    REQUIRE(count(first.begin(), first.end(), order_result_t::CANCEL) > 0);
    REQUIRE(count(first.begin(), first.end(), order_result_t::FILLED) > 0);

    // 不拒单时与只给 seed / pass 的随机序列一致（同一次抽样）
    REQUIRE(collect_final_statuses(424242, 0.5, 0.0) == collect_final_statuses(424242, 0.5));
}
