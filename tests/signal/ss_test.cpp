/*
 * Unit tests for signal server.
 */

#include "config_fake.h"
#include "md/md_fake.h"
#include "time/calendar_time_t.h"
#include "signal/signal_server_t.h"
#include "signal/signal_t.h"
#include "types/market_data_t.h"
#include <chrono>
#include <memory>
#include <thread>

#include <catch.hpp>

using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::time;
using namespace std;
using fake::config_t;

using ploutus::signal::signal_server_t;
using ss_t = ploutus::signal::signal_t;
using md_t = ploutus::types::market_data_t;

namespace
{
    class fake_receiver_t : public receptor_i
    {
        public:
            virtual void recv(const msg_t& msg) override final
            {
                if (msg.type == msg_t::ACK_MKT)
                {
                    result = *static_cast<const subscription_result_t*>(msg.buf);
                }
                else if (msg.type == msg_t::PUB_MKT)
                {
                    if (msg.buf == nullptr) return;

                    data = *static_cast<const market_data_t*>(msg.buf);
                }
                else if (msg.type == msg_t::ACK_SIG)
                {
                    signal_ptr_ = static_cast<const ss_t*>(msg.buf);
                    copy_signal_from(signal_ptr_);
                }
                else if (msg.type == msg_t::PUB_SIG)
                {
                    if (msg.buf == nullptr && signal_ptr_ != nullptr) copy_signal_from(signal_ptr_);
                }
                else if (msg.type == msg_t::AKU_MKT)
                {
                }
                else if (msg.type == msg_t::AKU_SIG)
                {
                }
                else
                {
                    REQUIRE(false);
                }
                is_recv = true;
                return;
            }

            const subscription_result_t& get_result()
            {
                return result;
            }

            const ss_t& get_signal()
            {
                return signal_storage_;
            }

            const market_data_t& get_data()
            {
                return data;
            }

            bool wait_recv(uint32_t timeout)
            {
                uint32_t time = 0;
                while(!is_recv && timeout)
                {
                    std::this_thread::sleep_for(
                            std::chrono::seconds(1));
                    if (++time > timeout) break;
                }
                return is_recv;
            }

            void clear_recv()
            {
                is_recv = false;
            }
        private:
            void copy_signal_from(const ss_t* src)
            {
                if (src == nullptr) return;
                signal_storage_.name = src->name;
                signal_storage_.value.store(src->value.load());
                signal_storage_.time.store(src->time.load());
                signal_storage_.local_time.store(src->local_time.load());
                signal_storage_.contract = src->contract;
                signal_storage_.is_accept = src->is_accept;
            }
            subscription_result_t result;
            market_data_t data;
            ss_t signal_storage_{};
            const ss_t* signal_ptr_ = nullptr;
            std::atomic<bool> is_recv;
    };
    class fake_receiver2_t : public receptor_i
    {
        public:
            fake_receiver2_t(shared_ptr<fake_receiver_t> rcv):
                rcv_(rcv)
            {
            }

            virtual void recv(const msg_t& msg) override final
            {
                if (msg.type == msg_t::ACK_MKT)
                {
                    md = static_cast<const md_t*>(msg.buf);
                    subscription_result_t result;
                    result.set_name(md->contract);
                    result.set_is_accept(md->is_accept);
                    msg_t m { msg_t::ACK_MKT, &result };
                    rcv_->recv(m);

                }
                else if (msg.type == msg_t::PUB_MKT)
                {
                    market_data_t data;
                    data.set_contract(md->contract);
                    data.mutable_timestamps()->set_exchange(md->timestamps.exchange);
                    data.mutable_timestamps()->set_dataserver(md->timestamps.dataserver);
                    data.set_lastprice(md->lastprice);
                    data.set_volume(md->volume);
                    data.set_turnover(md->turnover);
                    data.set_openinterest(md->openinterest);
                    auto bid = data.add_bid();
                    bid->set_price(md->bid[0].price);
                    bid->set_volume(md->bid[0].volume);
                    auto ask = data.add_ask();
                    ask->set_price(md->ask[0].price);
                    ask->set_volume(md->ask[0].volume);
                    data.set_max_price(md->max_price);
                    data.set_min_price(md->min_price);

                    msg_t m { msg_t::PUB_MKT, &data };
                    rcv_->recv(m);
                }
                else
                {
                    rcv_->recv(msg);
                }
                return;
            }
        private:
            shared_ptr<fake_receiver_t> rcv_;
            const md_t* md;
    };

} // namespace

static void validate(const market_data_t& d1, const market_data_t& d2)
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

static void _validate_result(const shared_ptr<fake_receiver_t>& rc, const string& name)
{
    REQUIRE(rc->wait_recv(10));
    REQUIRE(rc->get_signal().name == name);
    REQUIRE(rc->get_signal().is_accept == true);
}

static market_data_t _init_data()
{
    market_data_t data;
    data.set_contract("rb1705");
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
    return data;
}

TEST_CASE("ss", "[ss]")
{
    config_t::init_conf();
    using fake_md_t = fake::md_exchange_t;
    auto md = shared_ptr<fake_md_t>(new fake_md_t);
    auto ss = signal_server_t::new_signal_server(md);
    SECTION("test sub/uns md symbol")
    {
        auto rc = shared_ptr<fake_receiver_t>(new fake_receiver_t);
        subscription_t sub;
        sub.set_name("rb");
        msg_t msg = {msg_t::SUB_SYM, &sub};
        rc->clear_recv();
        ss->send(msg, rc);
        REQUIRE(rc->wait_recv(10));
        REQUIRE(sub.name() == "rb1705");
        REQUIRE(rc->get_result().name() == "rb1705");
        REQUIRE(rc->get_result().is_accept() == true);
        auto data = _init_data();
        rc->clear_recv();
        md->on_data(data);
        REQUIRE(rc->wait_recv(1));
        validate(data, rc->get_data());
        auto rc2 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
        rc2->clear_recv();
        sub.set_name("rb");
        ss->send(msg, rc2);
        REQUIRE(rc2->wait_recv(10));
        REQUIRE(rc2->get_result().name() == "rb1705");
        REQUIRE(rc2->get_result().is_accept() == true);
        unsubscription_t uns;
        msg.type = msg_t::UNS_SYM;
        msg.buf = &uns;
        rc->clear_recv();
        ss->send(msg, rc);
        REQUIRE(rc->wait_recv(1));
        data.set_lastprice(1111111.111111);
        rc2->clear_recv();
        rc->clear_recv();
        md->on_data(data);
        REQUIRE(rc2->wait_recv(1));
        validate(data, rc2->get_data());
        REQUIRE(!rc->wait_recv(1));
        REQUIRE(rc->get_data().lastprice() != data.lastprice());
        REQUIRE(md->get_uns().size() == 0);
        rc2->clear_recv();
        ss->send(msg, rc2);
        REQUIRE(rc2->wait_recv(1));
        REQUIRE(md->get_uns().size() == 1);
        REQUIRE(md->get_uns()[0] == "rb1705");
        rc2->clear_recv();
        rc->clear_recv();
        md->on_data(data);
        REQUIRE(!rc2->wait_recv(1));
        REQUIRE(!rc->wait_recv(1));
    }

    SECTION("test sub/uns signals")
    {
        auto rc1 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
        auto rc2 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
        auto rc3 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
        auto rc4 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
        auto rc4_cache = shared_ptr<fake_receiver2_t>(new fake_receiver2_t(rc4));
        subscription_signal_t sub;
        sub.set_is_local(true);
        sub.mutable_subscription()->set_name("rb_tv_PXDIFF_5s_SQRT");
        msg_t msg = {msg_t::SUB_SIG, &sub};
        rc1->clear_recv();
        ss->send(msg, rc1);
        _validate_result(rc1, "rb_tv_PXDIFF_5s_SQRT");
        rc2->clear_recv();
        ss->send(msg, rc2);
        _validate_result(rc2, "rb_tv_PXDIFF_5s_SQRT");

        sub.mutable_subscription()->set_name("rb_tv_TYPE_5s");
        rc3->clear_recv();
        ss->send(msg, rc3);
        _validate_result(rc3, "rb_tv_TYPE_5s");

        subscription_t subm;
        subm.set_name("rb");
        subm.set_is_local(true);
        msg_t m = {msg_t::SUB_SYM, &subm};
        rc4->clear_recv();
        ss->send(m, rc4_cache);
        REQUIRE(rc4->wait_recv(10));
        REQUIRE(rc4->get_result().name() == "rb1705");
        REQUIRE(rc4->get_result().is_accept() == true);

        auto data = _init_data();
        rc1->clear_recv();
        rc2->clear_recv();
        rc3->clear_recv();
        rc4->clear_recv();
        md->on_data(data);
        REQUIRE(rc4->wait_recv(1));
        validate(data, rc4->get_data());

        data.mutable_timestamps()->set_exchange(1000000000+1000);
        md->on_data(data);

        data.mutable_timestamps()->set_exchange(2000000000+1000);
        md->on_data(data);

        data.mutable_timestamps()->set_exchange(3000000000+1000);
        md->on_data(data);

        data.mutable_timestamps()->set_exchange(4000000000+1000);
        md->on_data(data);
        REQUIRE(!rc1->wait_recv(1));
        REQUIRE(!rc2->wait_recv(0));
        REQUIRE(!rc3->wait_recv(0));

        data.mutable_timestamps()->set_exchange(5000000000+1000);
        md->on_data(data);
        REQUIRE(rc1->wait_recv(1));
        REQUIRE(rc2->wait_recv(1));
        REQUIRE(rc3->wait_recv(1));
        REQUIRE(rc1->get_signal().value == 0);
        REQUIRE(rc1->get_signal().time == 5000000000+1000);
        REQUIRE(rc2->get_signal().value == 0);
        REQUIRE(rc2->get_signal().time == 5000000000+1000);
        REQUIRE(rc2->get_signal().value == 0);
        REQUIRE(rc2->get_signal().time == 5000000000+1000);

        unsubscription_t uns;
        msg.type = msg_t::UNS_SIG;
        msg.buf = &uns;
        rc1->clear_recv();
        ss->send(msg, rc1);
        REQUIRE(rc1->wait_recv(1));
        data.mutable_timestamps()->set_exchange(6000000000+2000);
        rc1->clear_recv();
        rc2->clear_recv();
        rc3->clear_recv();
        md->on_data(data);
        REQUIRE(!rc1->wait_recv(1));
        REQUIRE(rc2->wait_recv(1));
        REQUIRE(rc3->wait_recv(1));
        REQUIRE(rc1->get_signal().time == 5000000000+1000);
        REQUIRE(rc2->get_signal().time == 6000000000+2000);
        REQUIRE(rc3->get_signal().time == 6000000000+2000);
        REQUIRE(md->get_uns().size() == 0);

        rc3->clear_recv();
        ss->send(msg, rc3);
        REQUIRE(rc3->wait_recv(1));
        data.mutable_timestamps()->set_exchange(7000000000+2000);
        rc1->clear_recv();
        rc2->clear_recv();
        rc3->clear_recv();
        md->on_data(data);
        REQUIRE(!rc1->wait_recv(1));
        REQUIRE(rc2->wait_recv(1));
        REQUIRE(!rc3->wait_recv(0));
        REQUIRE(rc1->get_signal().time == 5000000000+1000);
        REQUIRE(rc2->get_signal().time == 7000000000+2000);
        REQUIRE(rc3->get_signal().time == 6000000000+2000);
        REQUIRE(md->get_uns().size() == 0);

        rc2->clear_recv();
        ss->send(msg, rc2);
        REQUIRE(rc2->wait_recv(1));
        REQUIRE(md->get_uns().size() == 0);

        rc4->clear_recv();
        msg.type = msg_t::UNS_SYM;
        ss->send(msg, rc4_cache);
        REQUIRE(rc4->wait_recv(1));

        data.mutable_timestamps()->set_exchange(8000000000+3000);
        rc1->clear_recv();
        rc2->clear_recv();
        rc3->clear_recv();
        rc4->clear_recv();
        md->on_data(data);
        REQUIRE(!rc1->wait_recv(1));
        REQUIRE(!rc2->wait_recv(0));
        REQUIRE(!rc3->wait_recv(0));
        REQUIRE(!rc4->wait_recv(0));
        REQUIRE(rc1->get_signal().time == 5000000000+1000);
        REQUIRE(rc2->get_signal().time == 7000000000+2000);
        REQUIRE(rc3->get_signal().time == 6000000000+2000);
        REQUIRE(md->get_uns().size() == 1);
    }
}

TEST_CASE("ss shutdown stops updating factors and ignores new requests", "[ss][shutdown]")
{
    config_t::init_conf();
    using fake_md_t = fake::md_exchange_t;
    for (const bool multithread : { false, true })
    {
        CAPTURE(multithread);
        auto md = make_shared<fake_md_t>();
        auto ss = signal_server_t::new_signal_server(md, multithread);
        auto rc = make_shared<fake_receiver_t>();
        subscription_signal_t sub;
        sub.set_is_local(true);
        sub.mutable_subscription()->set_name("rb_tv_TYPE_5s");
        msg_t msg = {msg_t::SUB_SIG, &sub};
        rc->clear_recv();
        ss->send(msg, rc);
        _validate_result(rc, "rb_tv_TYPE_5s");

        // 与上面 "test sub/uns signals" 同样的节奏：第 5 秒的行情出第一个因子值
        auto data = _init_data();
        rc->clear_recv();
        for (uint64_t second = 0; second <= 5; ++second)
        {
            data.mutable_timestamps()->set_exchange(second * 1000000000 + 1000);
            md->on_data(data);
        }
        REQUIRE(rc->wait_recv(1));
        REQUIRE(rc->get_signal().time == 5000000000 + 1000);

        ss->shutdown();
        ss->shutdown();

        // 关停后行情不再进因子计算，新订阅不受理
        rc->clear_recv();
        data.mutable_timestamps()->set_exchange(6000000000 + 2000);
        md->on_data(data);
        auto rc2 = make_shared<fake_receiver_t>();
        rc2->clear_recv();
        ss->send(msg, rc2);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        REQUIRE_FALSE(rc->wait_recv(0));
        REQUIRE_FALSE(rc2->wait_recv(0));
        REQUIRE(rc->get_signal().time == 5000000000 + 1000);
    }
}
