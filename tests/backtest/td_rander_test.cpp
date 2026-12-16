/*
 * Unit tests for ploutus::exchange::td_rander_t.
 */

#include <protobuf/order_t.pb.h>
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>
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
                    if (result.done() && result.status() == status) ++count;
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

    static void place(td_rander_t& td,
                      shared_ptr<recording_receptor_t> receptor,
                      const string& contract,
                      double price,
                      int64_t volume,
                      place_order_t::time_condition_t time_condition,
                      bool market_order = false)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_price(price);
        order.set_volume(volume);
        order.set_time_condition(time_condition);
        order.set_market_order(market_order);
        msg_t req{msg_t::PLC_ORD, &order};
        td.send(req, receptor);
    }

    // 推一个只有一档的 tick；量为 0 表示这一侧没有挂单
    static void push_tick(td_rander_t& td, const string& contract, double bid, int64_t bid_volume, double ask, int64_t ask_volume)
    {
        market_data_t md;
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(1);
        md.mutable_timestamps()->set_dataserver(1);
        auto* bid_level = md.add_bid();
        bid_level->set_price(bid);
        bid_level->set_volume(bid_volume);
        auto* ask_level = md.add_ask();
        ask_level->set_price(ask);
        ask_level->set_volume(ask_volume);
        msg_t msg{msg_t::PUB_MKT, &md};
        td.recv(msg);
    }

    static void cancel(td_rander_t& td, shared_ptr<recording_receptor_t> receptor, uint64_t local_id)
    {
        cancel_order_t abort;
        abort.set_local_id(local_id);
        msg_t req{msg_t::ABT_ORD, &abort};
        td.send(req, receptor);
    }

    // 记下收到的订阅请求
    class recording_md_t final : public sender_i
    {
        public:
            void send(msg_t& msg, shared_ptr<receptor_i> receptor) override final
            {
                REQUIRE(msg.type == msg_t::SUB_MKT);
                names_.push_back(static_cast<const subscription_t*>(msg.buf)->name());
                receptor_ = receptor;
            }

            vector<string> names_;
            shared_ptr<receptor_i> receptor_;
    };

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
            if (result.done()) statuses.push_back(result.status());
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
    REQUIRE(receptor->results().back().price() == 3000.0);
    REQUIRE(receptor->results().back().avg_filled_px() == 3000.0);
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

TEST_CASE("td_rander rests a GFD order that does not cross and fills it when the market reaches it", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    push_tick(td, "rb1705", 3000.0, 5, 3001.0, 5);

    place(td, receptor, "rb1705", 2999.0, 2, place_order_t::GFD);
    REQUIRE(receptor->results().size() == 2);   // NEW → ACCEPT，挂着
    REQUIRE(receptor->final_status() == order_result_t::ACCEPT);
    REQUIRE_FALSE(receptor->results().back().done());

    push_tick(td, "rb1705", 2999.0, 5, 3000.0, 5);   // 卖一还在 3000，买单 2999 够不着
    REQUIRE(receptor->results().size() == 2);

    push_tick(td, "rb1710", 2990.0, 5, 2998.0, 5);   // 别的合约的行情不撮合这张单
    REQUIRE(receptor->results().size() == 2);

    push_tick(td, "rb1705", 2998.0, 5, 2999.0, 5);
    REQUIRE(receptor->results().size() == 3);
    const auto& filled = receptor->results().back();
    REQUIRE(filled.status() == order_result_t::FILLED);
    REQUIRE(filled.done());
    REQUIRE(filled.price() == 2999.0);   // 挂单按自己的价成交
    REQUIRE(filled.avg_filled_px() == 2999.0);
    REQUIRE(filled.filled_volume() == 2);
    REQUIRE(filled.remain_volume() == 0);

    push_tick(td, "rb1705", 2990.0, 5, 2991.0, 5);   // 成交后不再回报
    REQUIRE(receptor->results().size() == 3);
}

TEST_CASE("td_rander fills a crossing order at the opposite best price", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    push_tick(td, "rb1705", 3000.0, 5, 3001.0, 5);

    place(td, receptor, "rb1705", 3005.0, 1, place_order_t::GFD);
    REQUIRE(receptor->final_status() == order_result_t::FILLED);
    REQUIRE(receptor->results().back().price() == 3001.0);

    place(td, receptor, "rb1705", 2995.0, -1, place_order_t::IOC);
    REQUIRE(receptor->final_status() == order_result_t::FILLED);
    REQUIRE(receptor->results().back().price() == 3000.0);
    REQUIRE(receptor->results().back().avg_filled_px() == 3000.0);   // 策略按它记 IOC 成交
    REQUIRE(receptor->results().back().filled_volume() == -1);
}

TEST_CASE("td_rander cancels an IOC order that does not cross", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    push_tick(td, "rb1705", 3000.0, 5, 3001.0, 5);

    place(td, receptor, "rb1705", 3000.0, 3, place_order_t::IOC);
    const auto& cancelled = receptor->results().back();
    REQUIRE(cancelled.status() == order_result_t::CANCEL);
    REQUIRE(cancelled.done());
    REQUIRE(cancelled.filled_volume() == 0);
    REQUIRE(cancelled.cancel_volume() == 3);
    REQUIRE(cancelled.remain_volume() == 0);
}

TEST_CASE("td_rander keeps a take-profit at the limit price resting until it is cancelled", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    push_tick(td, "rb1705", 3000.0, 5, 3001.0, 5);

    // 多头止盈：卖在涨停价
    place(td, receptor, "rb1705", 3240.0, -2, place_order_t::GFD);
    REQUIRE(receptor->final_status() == order_result_t::ACCEPT);
    const uint64_t local_id = receptor->results().back().local_id();

    push_tick(td, "rb1705", 3100.0, 5, 3101.0, 5);
    REQUIRE(receptor->final_status() == order_result_t::ACCEPT);

    cancel(td, receptor, local_id);
    const auto& cancelled = receptor->results().back();
    REQUIRE(cancelled.status() == order_result_t::CANCEL);
    REQUIRE(cancelled.local_id() == local_id);
    REQUIRE(cancelled.cancel_volume() == -2);
    REQUIRE(cancelled.remain_volume() == 0);
    REQUIRE(cancelled.done());

    // 已撤的单不再撮合，也不重复回撤单
    const auto count = receptor->results().size();
    push_tick(td, "rb1705", 3240.0, 5, 3241.0, 5);
    cancel(td, receptor, local_id);
    REQUIRE(receptor->results().size() == count);
}

TEST_CASE("td_rander fills a market order only when the opposite side has orders", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();

    push_tick(td, "rb1705", 3000.0, 5, 3001.0, 5);
    place(td, receptor, "rb1705", 0.0, 1, place_order_t::IOC, true);
    REQUIRE(receptor->final_status() == order_result_t::FILLED);
    REQUIRE(receptor->results().back().price() == 3001.0);

    push_tick(td, "rb1705", 3240.0, 5, 0.0, 0);   // 涨停：没有卖单
    place(td, receptor, "rb1705", 0.0, 1, place_order_t::IOC, true);
    REQUIRE(receptor->final_status() == order_result_t::CANCEL);
}

TEST_CASE("td_rander fills at the order price for contracts without market data", "[exchange][td_rander]")
{
    td_rander_t td(12345, 1.0);
    auto receptor = make_shared<recording_receptor_t>();
    push_tick(td, "rb1705", 3000.0, 5, 3001.0, 5);

    place(td, receptor, "rb1710", 2500.0, 1, place_order_t::GFD);
    REQUIRE(receptor->final_status() == order_result_t::FILLED);
    REQUIRE(receptor->results().back().price() == 2500.0);
}

TEST_CASE("td_rander watch_market subscribes the contract with itself as receptor", "[exchange][td_rander]")
{
    auto td = make_shared<td_rander_t>(12345, 1.0);
    auto md = make_shared<recording_md_t>();
    td->watch_market(md, "rb2705");

    REQUIRE(md->names_ == vector<string>{ "rb2705" });
    REQUIRE(md->receptor_.get() == static_cast<receptor_i*>(td.get()));
}
