/*
 * Unit tests for market data fake adapter.
 */

#include "md_fake.h"
#include "time/calendar_time_t.h"

#include <protobuf/subscription_t.pb.h>

#include <catch.hpp>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace std;
using namespace ploutus::i;
using namespace ploutus::time;
using namespace ploutus::protobuf;

namespace
{
    class fake_receiver_t : public receptor_i
    {
        public:
            // recv 在行情 worker 线程上调用，测试主线程读结果：先写数据再置 is_recv，读写都加锁。
            virtual void recv(const msg_t& msg) override final
            {
                if (msg.type == msg_t::ACK_MKT)
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    result = *static_cast<const subscription_result_t*>(msg.buf);
                }
                else if (msg.type == msg_t::PUB_MKT)
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    data = *static_cast<const market_data_t*>(msg.buf);
                }
                else if (msg.type != msg_t::AKU_MKT)
                {
                    REQUIRE(false);
                }

                is_recv = true;
            }

            subscription_result_t get_result()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return result;
            }

            market_data_t get_data()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return data;
            }

            bool wait_recv(uint32_t timeout)
            {
                uint32_t time = 0;
                while(!is_recv)
                {
                    std::this_thread::sleep_for(
                            std::chrono::seconds(1));
                    if (++time > timeout) return false;
                }
                return true;
            }

            void clear_recv()
            {
                is_recv = false;
            }

        private:
            std::mutex mutex_;
            subscription_result_t result;
            market_data_t data;
            std::atomic<bool> is_recv;
    };

    // 按合约记录收到的 lastprice 顺序；偶尔停一下，放大 worker 之间的调度差异。
    class order_receiver_t : public receptor_i
    {
        public:
            virtual void recv(const msg_t& msg) override final
            {
                if (msg.type == msg_t::ACK_MKT)
                {
                    ++acks_;
                    return;
                }

                if (msg.type != msg_t::PUB_MKT) return;

                const auto& data = *static_cast<const market_data_t*>(msg.buf);
                if (static_cast<int64_t>(data.lastprice()) % 7 == 0) std::this_thread::sleep_for(std::chrono::microseconds(50));

                std::lock_guard<std::mutex> lock(mutex_);
                seen_[data.contract()].push_back(data.lastprice());
            }

            size_t count()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                size_t total = 0;
                for (const auto& item : seen_)
                {
                    total += item.second.size();
                }

                return total;
            }

            std::vector<double> seen(const std::string& contract)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return seen_[contract];
            }

            std::atomic<int> acks_{0};

        private:
            std::mutex mutex_;
            std::map<std::string, std::vector<double>> seen_;
    };

} // namespace

static void _validate(const market_data_t& d1, const market_data_t& d2)
{
    REQUIRE(d1.contract() == d2.contract());
    REQUIRE(d1.timestamps().exchange() == d2.timestamps().exchange());
    REQUIRE(d1.timestamps().dataserver() < d2.timestamps().dataserver());
    REQUIRE(d1.lastprice() == d2.lastprice());
    REQUIRE(d1.turnover() == d2.turnover());
    REQUIRE(d1.openinterest() == d2.openinterest());
    REQUIRE(d1.bid(0).price() == d2.bid(0).price());
    REQUIRE(d1.bid(0).volume() == d2.bid(0).volume());
    REQUIRE(d1.ask(0).price() == d2.ask(0).price());
    REQUIRE(d1.ask(0).volume() == d2.ask(0).volume());
    REQUIRE(d1.max_price() == d2.max_price());
    REQUIRE(d1.min_price() == d2.min_price());
}

TEST_CASE("md", "[md]")
{
    using fake_md_t = fake::md_exchange_t;
    auto md = shared_ptr<fake_md_t>(new fake_md_t);
    auto rc = shared_ptr<fake_receiver_t>(new fake_receiver_t);
    subscription_t sub;
    sub.set_name("hahaha");
    msg_t msg = {msg_t::SUB_MKT, &sub};
    rc->clear_recv();
    md->send(msg, rc);
    REQUIRE(rc->wait_recv(10));
    REQUIRE(rc->get_result().name() == "hahaha");
    REQUIRE(rc->get_result().is_accept() == true);
    market_data_t data;
    data.set_contract("hahaha");
    data.mutable_timestamps()->set_exchange(1000);
    data.mutable_timestamps()->set_dataserver(
            calendar_time_t::local_time().nano_since_epoch());
    data.set_lastprice(123.123);
    data.set_turnover(456.456);
    data.set_openinterest(789);
    auto bid = data.add_bid();
    bid->set_price(321.321);
    bid->set_volume(654);
    auto ask = data.add_ask();
    ask->set_price(123.456);
    ask->set_volume(654321);
    data.set_max_price(987654321.987654321);
    data.set_min_price(123456789.123456789);
    rc->clear_recv();
    md->on_data(data);
    REQUIRE(rc->wait_recv(1));
    _validate(data, rc->get_data());
    auto rc2 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
    rc2->clear_recv();
    md->send(msg, rc2);
    REQUIRE(rc2->wait_recv(10));
    REQUIRE(rc2->get_result().name() == "hahaha");
    REQUIRE(rc2->get_result().is_accept() == true);
    unsubscription_t uns;
    msg.type = msg_t::UNS_MKT;
    msg.buf = &uns;
    rc->clear_recv();
    md->send(msg, rc);
    REQUIRE(rc->wait_recv(1));
    data.set_lastprice(1111111.111111);
    rc2->clear_recv();
    rc->clear_recv();
    md->on_data(data);
    REQUIRE(rc2->wait_recv(1));
    _validate(data, rc2->get_data());
    REQUIRE(!rc->wait_recv(1));
    REQUIRE(rc->get_data().lastprice() != data.lastprice());
    REQUIRE(md->get_uns().size() == 0);
    rc2->clear_recv();
    md->send(msg, rc2);
    REQUIRE(rc2->wait_recv(1));
    REQUIRE(md->get_uns().size() == 1);
    REQUIRE(md->get_uns()[0] == "hahaha");
    rc2->clear_recv();
    rc->clear_recv();
    md->on_data(data);
    REQUIRE(!rc2->wait_recv(1));
    REQUIRE(!rc->wait_recv(1));
}

TEST_CASE("ftdc md delivers ticks of one contract in arrival order", "[md][order]")
{
    using fake_md_t = fake::md_exchange_t;
    auto md = std::make_shared<fake_md_t>();
    auto rc = std::make_shared<order_receiver_t>();
    const std::vector<std::string> contracts = { "c1", "c2" };
    for (const auto& contract : contracts)
    {
        subscription_t sub;
        sub.set_name(contract);
        msg_t msg = { msg_t::SUB_MKT, &sub };
        md->send(msg, rc);
    }

    const auto ack_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (rc->acks_ < static_cast<int>(contracts.size()) && std::chrono::steady_clock::now() < ack_deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    REQUIRE(rc->acks_ == static_cast<int>(contracts.size()));
    const int ticks = 2000;
    const auto base = calendar_time_t::local_time().nano_since_epoch();
    for (int i = 1; i <= ticks; ++i)
    {
        for (const auto& contract : contracts)
        {
            market_data_t data;
            data.set_contract(contract);
            data.mutable_timestamps()->set_exchange(base + static_cast<uint64_t>(i) * 1000000);
            data.set_lastprice(i);
            data.set_volume(i);
            auto bid = data.add_bid();
            bid->set_price(i - 0.5);
            bid->set_volume(1);
            auto ask = data.add_ask();
            ask->set_price(i + 0.5);
            ask->set_volume(1);
            data.set_max_price(1e9);
            data.set_min_price(0);
            md->on_data(data);
        }
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (rc->count() < contracts.size() * ticks && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    for (const auto& contract : contracts)
    {
        const auto seen = rc->seen(contract);
        REQUIRE(seen.size() == static_cast<size_t>(ticks));
        size_t out_of_order = 0;
        for (size_t i = 1; i < seen.size(); ++i)
        {
            if (seen[i] <= seen[i - 1]) ++out_of_order;
        }

        INFO(contract << " out_of_order=" << out_of_order);
        REQUIRE(out_of_order == 0);
    }
}
