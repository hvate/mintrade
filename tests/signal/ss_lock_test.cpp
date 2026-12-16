/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ss_lock_test — signal 模块的锁与订阅状态：回调不在锁里、退订不和分发互等、
 * 配置不对时回拒绝、被拒的合约能重订、同合约 port/dep、分发时订阅者抛异常、因子缓存一致读。
 */

#include "config_fake.h"
#include "signal/signal_t.h"
#include "signal/batcher_i.h"
#include "signal/map_reducer_t.h"
#include "signal/signal_server_t.h"
#include "signal/algorithm_factory_t.h"
#include "types/market_data_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"

#include <map>
#include <set>
#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>
#include <functional>
#include <stdexcept>

#include <catch.hpp>

using fake::config_t;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::signal::batcher_i;
using ploutus::signal::ack_state_t;
using ploutus::signal::map_reducer_t;
using ploutus::signal::signal_server_t;
using ploutus::signal::algorithm_factory_t;

namespace
{
    const uint64_t k_second = 1000000000ULL;
    const uint64_t k_t0 = 1700000000ULL * k_second;

    // 本文件用的因子：rb → rb1705，rb1 → rb1710（见 config_fake.h）
    void load_signals()
    {
        config_t::init_conf();
        config_t::_load_conf("signal", R"({
            "rb_tv_TYPE_5s": {"name": "rb_tv_TYPE_5s", "len": 5, "var": "tv", "calc": "TYPE", "type": "src", "port": "rb"},
            "rb1_tv_TYPE_1s": {"name": "rb1_tv_TYPE_1s", "len": 1, "var": "tv", "calc": "TYPE", "type": "src", "port": "rb1"},
            "rb_rel_rb1_1s": {"name": "rb_rel_rb1_1s", "len": 1, "beta": 1.0, "var": "rel", "type": "src", "port": "rb", "dep": "rb1"},
            "rb_rel_rb_1s": {"name": "rb_rel_rb_1s", "len": 1, "beta": 1.0, "var": "rel", "type": "src", "port": "rb", "dep": "rb"},
            "rb_bv_BADCALC_1s": {"name": "rb_bv_BADCALC_1s", "len": 1, "var": "bv", "calc": "FOO", "pwr": "LINEAR", "mode": "SHIFT", "type": "src", "port": "rb"},
            "rb_bv_NOCALC_1s": {"name": "rb_bv_NOCALC_1s", "len": 1, "var": "bv", "pwr": "LINEAR", "mode": "SHIFT", "type": "src", "port": "rb"},
            "rb_bv_BADPWR_1s": {"name": "rb_bv_BADPWR_1s", "len": 1, "var": "bv", "calc": "DIFF", "pwr": "CUBE", "mode": "SHIFT", "type": "src", "port": "rb"},
            "rb_bv_BADMODE_1s": {"name": "rb_bv_BADMODE_1s", "len": 1, "var": "bv", "calc": "DIFF", "pwr": "LINEAR", "mode": "MEDIAN", "type": "src", "port": "rb"},
            "rb_return_BADFIELD_1s": {"name": "rb_return_BADFIELD_1s", "len": 1, "var": "return", "field": "close", "type": "src", "port": "rb"},
            "rb_tv_BADCALC_1s": {"name": "rb_tv_BADCALC_1s", "len": 1, "var": "tv", "calc": "FOO", "type": "src", "port": "rb"},
            "rb_tv_PXDIFF_BADPWR_1s": {"name": "rb_tv_PXDIFF_BADPWR_1s", "len": 1, "var": "tv", "calc": "PXDIFF", "pwr": "CUBE", "type": "src", "port": "rb"},
            "rb_rel_NODEP_1s": {"name": "rb_rel_NODEP_1s", "len": 1, "beta": 1.0, "var": "rel", "type": "src", "port": "rb"},
            "rb_xx_BADVAR_1s": {"name": "rb_xx_BADVAR_1s", "len": 1, "var": "xx", "type": "src", "port": "rb"}
        })");
    }

    market_data_t make_tick(const std::string& contract, uint64_t t)
    {
        market_data_t md;
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(t);
        md.mutable_timestamps()->set_dataserver(t);
        md.set_lastprice(100);
        md.set_volume(static_cast<int64_t>(t / k_second));
        md.set_turnover(1000);
        auto bid = md.add_bid();
        bid->set_price(99);
        bid->set_volume(1);
        auto ask = md.add_ask();
        ask->set_price(101);
        ask->set_volume(1);
        return md;
    }

    // 假 Md：SUB_MKT 当场回 ACK（reject 里的合约回拒绝），deliver 在调用线程上把行情推给该合约的订阅者
    class sync_md_t : public sender_i
    {
        public:
            void send(msg_t& msg, std::shared_ptr<receptor_i> receptor) override
            {
                if (msg.type == msg_t::SUB_MKT)
                {
                    const auto& sub = *static_cast<subscription_t*>(msg.buf);
                    bool accept = false;
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        accept = rejected_.count(sub.name()) == 0;
                        ++sub_count_[sub.name()];
                        if (accept) receptors_.emplace(sub.name(), receptor);
                    }

                    subscription_result_t result;
                    result.set_name(sub.name());
                    result.set_is_accept(accept);
                    msg_t ack = { msg_t::ACK_MKT, &result };
                    receptor->recv(ack);
                    return;
                }

                if (msg.type == msg_t::UNS_MKT)
                {
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        ++uns_count_;
                        for (auto it = receptors_.begin(); it != receptors_.end();)
                        {
                            it = it->second == receptor ? receptors_.erase(it) : std::next(it);
                        }
                    }

                    unsubscription_result_t result;
                    result.set_is_complete(true);
                    msg_t aku = { msg_t::AKU_MKT, &result };
                    receptor->recv(aku);
                }
            }

            void reject(const std::string& contract, bool on)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (on)
                {
                    rejected_.insert(contract);
                    return;
                }
                rejected_.erase(contract);
            }

            void deliver(const std::string& contract, uint64_t t)
            {
                auto md = make_tick(contract, t);
                std::vector<std::shared_ptr<receptor_i>> targets;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    auto range = receptors_.equal_range(contract);
                    for (auto it = range.first; it != range.second; ++it)
                    {
                        targets.push_back(it->second);
                    }
                }

                msg_t pub = { msg_t::PUB_MKT, &md };
                for (const auto& target : targets)
                {
                    target->recv(pub);
                }
            }

            int sub_count(const std::string& contract)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return sub_count_[contract];
            }

            int uns_count()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return uns_count_;
            }

        private:
            std::mutex mutex_;
            std::set<std::string> rejected_;
            std::map<std::string, int> sub_count_;
            int uns_count_ = 0;
            std::multimap<std::string, std::shared_ptr<receptor_i>> receptors_;
    };

    // 像 regression_t：recv 全程持策略锁；hook 在锁里调，可在回调里再订阅 / 退订
    class probe_t : public receptor_i
    {
        public:
            explicit probe_t(bool local)
              : local_(local)
            {
            }

            void recv(const msg_t& msg) override
            {
                std::lock_guard<std::recursive_mutex> lock(mutex_);
                switch (msg.type)
                {
                    case msg_t::ACK_SIG:
                        record_ack_sig(msg);
                        break;

                    case msg_t::PUB_SIG:
                        ++pub_sig;
                        break;

                    case msg_t::ACK_MKT:
                        ++ack_mkt;
                        break;

                    case msg_t::PUB_MKT:
                        ++pub_mkt;
                        break;

                    case msg_t::AKU_SIG:
                        ++aku_sig;
                        break;

                    default:
                        break;
                }

                if (hook) hook(msg);
            }

            // 收到过这个因子的 ACK_SIG：1 接受，0 拒绝，-1 没收到
            int ack_of(const std::string& name)
            {
                std::lock_guard<std::recursive_mutex> lock(mutex_);
                auto it = acks_.find(name);
                return it == acks_.end() ? -1 : (it->second ? 1 : 0);
            }

            // local 订阅 ACK 时交来的因子缓存
            const ploutus::signal::signal_t* cache_of(const std::string& name)
            {
                std::lock_guard<std::recursive_mutex> lock(mutex_);
                auto it = caches_.find(name);
                return it == caches_.end() ? nullptr : it->second;
            }

            void send_sub_sig(const std::shared_ptr<sender_i>& ss, const std::string& name)
            {
                subscription_signal_t sub;
                sub.set_is_local(local_);
                sub.mutable_subscription()->set_name(name);
                msg_t msg = { msg_t::SUB_SIG, &sub };
                ss->send(msg, self.lock());
            }

            void send_sub_sym(const std::shared_ptr<sender_i>& ss, const std::string& symbol)
            {
                subscription_t sub;
                sub.set_name(symbol);
                sub.set_is_local(true);
                msg_t msg = { msg_t::SUB_SYM, &sub };
                ss->send(msg, self.lock());
            }

            void send_uns_sig(const std::shared_ptr<sender_i>& ss)
            {
                unsubscription_t uns;
                msg_t msg = { msg_t::UNS_SIG, &uns };
                ss->send(msg, self.lock());
            }

            void send_uns_all(const std::shared_ptr<sender_i>& ss)
            {
                unsubscription_t uns;
                msg_t msg = { msg_t::UNS_SYM, &uns };
                ss->send(msg, self.lock());
                msg.type = msg_t::UNS_SIG;
                ss->send(msg, self.lock());
            }

            std::weak_ptr<probe_t> self;
            std::function<void(const msg_t&)> hook;  // 开始收消息前设好
            std::atomic<int> pub_sig{ 0 };
            std::atomic<int> ack_mkt{ 0 };
            std::atomic<int> pub_mkt{ 0 };
            std::atomic<int> aku_sig{ 0 };

        private:
            void record_ack_sig(const msg_t& msg)
            {
                if (local_)
                {
                    auto signal = static_cast<const ploutus::signal::signal_t*>(msg.buf);
                    acks_[signal->name] = signal->is_accept;
                    caches_[signal->name] = signal;
                    return;
                }

                auto result = static_cast<const subscription_result_t*>(msg.buf);
                acks_[result->name()] = result->is_accept();
            }

            const bool local_;
            std::recursive_mutex mutex_;
            std::map<std::string, bool> acks_;
            std::map<std::string, const ploutus::signal::signal_t*> caches_;
    };

    std::shared_ptr<probe_t> make_probe(bool local)
    {
        auto probe = std::make_shared<probe_t>(local);
        probe->self = probe;
        return probe;
    }

    // 在另一个线程里跑 body，限时内跑完返回 true；没跑完（互等）时放掉那个线程，返回 false
    bool finishes_within(std::chrono::milliseconds timeout, std::function<void()> body)
    {
        auto done = std::make_shared<std::promise<void>>();
        auto future = done->get_future();
        std::thread worker([done, body] {
            body();
            done->set_value();
        });

        if (future.wait_for(timeout) == std::future_status::ready)
        {
            worker.join();
            return true;
        }
        worker.detach();
        return false;
    }

    // 计数的 batcher：start / stop 次数
    class counting_batcher_t : public batcher_i
    {
        public:
            void start() override
            {
                ++starts;
            }

            void stop() override
            {
                ++stops;
            }

            std::atomic<int> starts{ 0 };
            std::atomic<int> stops{ 0 };
    };

    // 计数的 calc 替身：throw_on_pub 时收到 PUB_MKT 抛异常
    class counting_rcv_t : public receptor_i
    {
        public:
            explicit counting_rcv_t(bool throw_on_pub = false)
              : throw_on_pub_(throw_on_pub)
            {
            }

            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ACK_MKT)
                {
                    ++acks;
                    accepted = static_cast<const subscription_result_t*>(msg.buf)->is_accept();
                    return;
                }

                if (msg.type != msg_t::PUB_MKT) return;

                ++pubs;
                if (throw_on_pub_) throw std::runtime_error("receptor failed");
            }

            std::atomic<int> acks{ 0 };
            std::atomic<int> pubs{ 0 };
            std::atomic<bool> accepted{ false };

        private:
            const bool throw_on_pub_;
    };

    void ack_mkt(map_reducer_t& reducer, const std::string& contract, bool accept)
    {
        subscription_result_t result;
        result.set_name(contract);
        result.set_is_accept(accept);
        msg_t ack = { msg_t::ACK_MKT, &result };
        reducer.recv(ack);
    }

    void pub_mkt(map_reducer_t& reducer, const std::string& contract, uint64_t t)
    {
        auto md = make_tick(contract, t);
        msg_t pub = { msg_t::PUB_MKT, &md };
        reducer.recv(pub);
    }
} // namespace

TEST_CASE("ss: strategy unsubscribing inside its PUB_MKT does not deadlock with another contract's batch", "[ss][lock]")
{
    load_signals();
    for (const bool local : { true, false })
    {
        for (const bool multi_thread : { false, true })
        {
            CAPTURE(local);
            CAPTURE(multi_thread);
            auto md = std::make_shared<sync_md_t>();
            auto ss = signal_server_t::new_signal_server(md, multi_thread);
            auto strategy = make_probe(local);

            // 策略交易 rb1705，因子挂在 rb1710 上
            strategy->send_sub_sym(ss, "rb");
            strategy->send_sub_sig(ss, "rb1_tv_TYPE_1s");
            REQUIRE(strategy->ack_of("rb1_tv_TYPE_1s") == 1);

            uint64_t t = k_t0;
            for (int i = 0; i < 5; ++i, t += k_second)
            {
                md->deliver("rb1710", t);
            }
            REQUIRE(strategy->pub_sig > 0);

            // rb1705 的行情线程：策略持锁退订全部；同时 rb1710 的行情线程在批结束要通知这个策略
            std::atomic<bool> armed{ true };
            std::atomic<bool> holding{ false };
            strategy->hook = [&, ss](const msg_t& msg) {
                if (msg.type != msg_t::PUB_MKT || !armed.exchange(false)) return;

                holding = true;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                strategy->send_uns_all(ss);
            };

            const bool finished = finishes_within(std::chrono::seconds(5), [&, t] {
                std::thread rb1710([&, t] {
                    while (!holding) std::this_thread::yield();

                    md->deliver("rb1710", t);
                });
                md->deliver("rb1705", t);
                rb1710.join();
            });
            REQUIRE(finished);
            REQUIRE(strategy->aku_sig == 1);

            // 退订后的行情不再送到策略
            const int pubs = strategy->pub_sig;
            md->deliver("rb1710", t + k_second);
            md->deliver("rb1710", t + 2 * k_second);
            REQUIRE(strategy->pub_sig == pubs);
            strategy->hook = nullptr;
        }
    }
}

TEST_CASE("ss: strategy can subscribe again from inside ACK callbacks", "[ss][lock]")
{
    load_signals();
    auto md = std::make_shared<sync_md_t>();
    auto ss = signal_server_t::new_signal_server(md);

    SECTION("ACK_SIG of an already-ready signal")
    {
        auto first = make_probe(false);
        first->send_sub_sig(ss, "rb1_tv_TYPE_1s");
        REQUIRE(first->ack_of("rb1_tv_TYPE_1s") == 1);

        // calc 已就绪：第二个订阅者的 ACK_SIG 当场回，回调里再订另一个因子
        auto second = make_probe(false);
        second->hook = [second, ss](const msg_t& msg) {
            if (msg.type == msg_t::ACK_SIG && static_cast<const subscription_result_t*>(msg.buf)->name() == "rb1_tv_TYPE_1s")
            {
                second->send_sub_sig(ss, "rb_tv_TYPE_5s");
            }
        };
        REQUIRE(finishes_within(std::chrono::seconds(5), [&] { second->send_sub_sig(ss, "rb1_tv_TYPE_1s"); }));
        REQUIRE(second->ack_of("rb1_tv_TYPE_1s") == 1);
        REQUIRE(second->ack_of("rb_tv_TYPE_5s") == 1);
        second->hook = nullptr;
    }

    SECTION("ACK_MKT of a local SUB_SYM")
    {
        auto probe = make_probe(true);
        probe->hook = [probe, ss](const msg_t& msg) {
            if (msg.type == msg_t::ACK_MKT) probe->send_sub_sig(ss, "rb_tv_TYPE_5s");
        };
        REQUIRE(finishes_within(std::chrono::seconds(5), [&] { probe->send_sub_sym(ss, "rb"); }));
        REQUIRE(probe->ack_mkt == 1);
        REQUIRE(probe->ack_of("rb_tv_TYPE_5s") == 1);
        probe->hook = nullptr;
    }
}

TEST_CASE("ss: unsupported signal config is rejected instead of terminating", "[ss][config]")
{
    load_signals();
    const std::vector<std::string> bad = {
        "rb_bv_BADCALC_1s", "rb_bv_NOCALC_1s", "rb_bv_BADPWR_1s", "rb_bv_BADMODE_1s", "rb_return_BADFIELD_1s",
        "rb_tv_BADCALC_1s", "rb_tv_PXDIFF_BADPWR_1s", "rb_rel_NODEP_1s"
    };
    for (const auto& name : bad)
    {
        CAPTURE(name);
        REQUIRE_FALSE(algorithm_factory_t::is_supported(name));
    }
    REQUIRE(algorithm_factory_t::is_supported("rb1_tv_TYPE_1s"));
    REQUIRE(algorithm_factory_t::is_supported("rb_rel_rb1_1s"));

    for (const bool local : { true, false })
    {
        CAPTURE(local);
        auto md = std::make_shared<sync_md_t>();
        auto ss = signal_server_t::new_signal_server(md);
        auto probe = make_probe(local);
        for (const auto& name : bad)
        {
            CAPTURE(name);
            probe->send_sub_sig(ss, name);
            REQUIRE(probe->ack_of(name) == 0);
        }

        // var 不认识的由 signal_parser_t::is_valid 拦下
        probe->send_sub_sig(ss, "rb_xx_BADVAR_1s");
        REQUIRE(probe->ack_of("rb_xx_BADVAR_1s") == 0);
        REQUIRE(md->sub_count("rb1705") == 0);

        // 之后正常的订阅不受影响
        probe->send_sub_sig(ss, "rb_tv_TYPE_5s");
        REQUIRE(probe->ack_of("rb_tv_TYPE_5s") == 1);
    }
}

TEST_CASE("ss: a contract rejected by md can be subscribed again", "[ss][erred]")
{
    load_signals();
    auto md = std::make_shared<sync_md_t>();
    auto ss = signal_server_t::new_signal_server(md);

    SECTION("single contract")
    {
        md->reject("rb1710", true);
        auto first = make_probe(false);
        first->send_sub_sig(ss, "rb1_tv_TYPE_1s");
        REQUIRE(first->ack_of("rb1_tv_TYPE_1s") == 0);

        md->reject("rb1710", false);
        auto second = make_probe(false);
        second->send_sub_sig(ss, "rb1_tv_TYPE_1s");
        REQUIRE(second->ack_of("rb1_tv_TYPE_1s") == 1);
        REQUIRE(md->sub_count("rb1710") == 2);

        for (int i = 0; i < 5; ++i)
        {
            md->deliver("rb1710", k_t0 + i * k_second);
        }
        REQUIRE(second->pub_sig > 0);
    }

    SECTION("dep contract rejected: the other leg's ticks are ignored, then resubscribe works")
    {
        md->reject("rb1710", true);
        auto first = make_probe(false);
        first->send_sub_sig(ss, "rb_rel_rb1_1s");
        REQUIRE(first->ack_of("rb_rel_rb1_1s") == 0);
        for (int i = 0; i < 3; ++i)
        {
            md->deliver("rb1705", k_t0 + i * k_second);
        }
        REQUIRE(first->pub_sig == 0);

        md->reject("rb1710", false);
        auto second = make_probe(false);
        second->send_sub_sig(ss, "rb_rel_rb1_1s");
        REQUIRE(second->ack_of("rb_rel_rb1_1s") == 1);
    }
}

TEST_CASE("ss: rel signal whose port and dep are the same contract becomes ready", "[ss][dep]")
{
    load_signals();
    auto md = std::make_shared<sync_md_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto probe = make_probe(true);
    probe->send_sub_sig(ss, "rb_rel_rb_1s");
    REQUIRE(probe->ack_of("rb_rel_rb_1s") == 1);
    REQUIRE(md->sub_count("rb1705") == 1);

    // local 订阅的缓存在 ACK 时就带上因子本合约
    auto cache = probe->cache_of("rb_rel_rb_1s");
    REQUIRE(cache != nullptr);
    REQUIRE(cache->contract == "rb1705");
}

TEST_CASE("ss: unsubscribing one strategy leaves a shared signal running for the other", "[ss][lock]")
{
    load_signals();
    auto md = std::make_shared<sync_md_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto a = make_probe(false);
    auto b = make_probe(false);
    a->send_sub_sig(ss, "rb1_tv_TYPE_1s");
    b->send_sub_sig(ss, "rb1_tv_TYPE_1s");
    REQUIRE(a->ack_of("rb1_tv_TYPE_1s") == 1);
    REQUIRE(b->ack_of("rb1_tv_TYPE_1s") == 1);

    a->send_uns_sig(ss);
    REQUIRE(a->aku_sig == 1);
    REQUIRE(md->uns_count() == 0);
    for (int i = 0; i < 5; ++i)
    {
        md->deliver("rb1710", k_t0 + i * k_second);
    }
    REQUIRE(a->pub_sig == 0);
    REQUIRE(b->pub_sig > 0);

    b->send_uns_sig(ss);
    REQUIRE(md->uns_count() == 1);
}

TEST_CASE("map_reducer: del by batcher removes only that strategy's pairs", "[ss][map_reducer]")
{
    auto reducer = map_reducer_t::new_map_reducer("rb1705");
    auto calc = std::make_shared<counting_rcv_t>();
    auto other_calc = std::make_shared<counting_rcv_t>();
    auto batcher_a = std::make_shared<counting_batcher_t>();
    auto batcher_b = std::make_shared<counting_batcher_t>();

    REQUIRE(reducer->add(calc, batcher_a) == ack_state_t::kPending);
    REQUIRE(reducer->add(calc, batcher_b) == ack_state_t::kPending);
    ack_mkt(*reducer, "rb1705", true);
    REQUIRE(calc->acks == 1);
    REQUIRE(reducer->add(other_calc, batcher_a) == ack_state_t::kAccepted);

    // 策略 a 退订：它的 batcher 和只挂在它上面的 calc 都摘掉，b 还在用的 calc 留下
    reducer->del({}, { batcher_a });
    pub_mkt(*reducer, "rb1705", k_t0);
    REQUIRE(batcher_a->starts == 0);
    REQUIRE(batcher_b->starts == 1);
    REQUIRE(batcher_b->stops == 1);
    REQUIRE(calc->pubs == 1);
    REQUIRE(other_calc->pubs == 0);

    REQUIRE_FALSE(reducer->empty());
    reducer->del({ calc }, {});
    REQUIRE(reducer->empty());
}

TEST_CASE("map_reducer: rejected contract rejects later subscribers without registering them", "[ss][map_reducer][erred]")
{
    auto reducer = map_reducer_t::new_map_reducer("rb1710");
    auto calc = std::make_shared<counting_rcv_t>();
    auto batcher = std::make_shared<counting_batcher_t>();
    REQUIRE(reducer->add(calc, batcher) == ack_state_t::kPending);
    ack_mkt(*reducer, "rb1710", false);
    REQUIRE(calc->acks == 1);
    REQUIRE_FALSE(calc->accepted);
    REQUIRE(reducer->erred());

    auto late = std::make_shared<counting_rcv_t>();
    REQUIRE(reducer->add(late, batcher) == ack_state_t::kRejected);
    reducer->del({ calc }, {});
    REQUIRE(reducer->empty());
}

TEST_CASE("map_reducer: a throwing receptor neither hangs the dispatch nor unbalances batchers", "[ss][map_reducer]")
{
    for (const bool multi_thread : { false, true })
    {
        CAPTURE(multi_thread);
        auto reducer = map_reducer_t::new_map_reducer("rb1705", multi_thread);
        auto bad = std::make_shared<counting_rcv_t>(true);
        auto good = std::make_shared<counting_rcv_t>();
        auto batcher = std::make_shared<counting_batcher_t>();
        reducer->add(bad, batcher);
        reducer->add(good, batcher);
        ack_mkt(*reducer, "rb1705", true);

        REQUIRE(finishes_within(std::chrono::seconds(5), [&] {
            for (int i = 0; i < 3; ++i)
            {
                pub_mkt(*reducer, "rb1705", k_t0 + i * k_second);
            }
        }));
        REQUIRE(bad->pubs == 3);
        REQUIRE(good->pubs == 3);
        REQUIRE(batcher->starts == 3);
        REQUIRE(batcher->stops == 3);
        reducer->shutdown();
    }
}

TEST_CASE("signal_t: snapshot never mixes value and timestamps of different updates", "[ss][cacher]")
{
    ploutus::signal::signal_t signal{};
    std::atomic<bool> stop{ false };
    std::thread writer([&] {
        for (uint64_t i = 1; !stop; ++i)
        {
            signal.begin_update();
            signal.value = static_cast<double>(i);
            signal.time = i;
            signal.local_time = i;
            signal.end_update();
        }
    });

    bool consistent = true;
    for (int i = 0; i < 200000 && consistent; ++i)
    {
        const auto snapshot = signal.snapshot();
        consistent = snapshot.time == snapshot.local_time && snapshot.value == static_cast<double>(snapshot.time);
    }
    stop = true;
    writer.join();
    REQUIRE(consistent);
}
