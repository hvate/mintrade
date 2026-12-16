/*
 * Unit tests for ploutus::exchange::md_merger_t (多路行情主备合并)。
 */

#include "md_fake.h"

#include <ploutus/exchange/md_merger_t.h>

#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>

#include <catch.hpp>

#include <atomic>
#include <chrono>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono;
using ploutus::exchange::md_merger_t;
using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::protobuf::unsubscription_t;

namespace
{
    // 可控的假行情源：记录订阅，手动推 tick、手动或自动回 ACK。
    class fake_source_t : public sender_i
    {
        public:
            explicit fake_source_t(bool accept = true, bool auto_ack = true)
              : accept_(accept), auto_ack_(auto_ack)
            {
            }

            virtual void send(msg_t& msg, std::shared_ptr<receptor_i> receptor) override
            {
                if (msg.type == msg_t::SUB_MKT)
                {
                    const auto& sub = *static_cast<const subscription_t*>(msg.buf);
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        receptors_[sub.name()] = receptor;
                        ++subscribes_;
                    }

                    if (auto_ack_) ack(sub.name(), accept_);
                }
                else if (msg.type == msg_t::UNS_MKT)
                {
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        for (auto it = receptors_.begin(); it != receptors_.end(); )
                        {
                            it = it->second == receptor ? receptors_.erase(it) : std::next(it);
                        }

                        ++unsubscribes_;
                    }

                    unsubscription_result_t result;
                    result.set_is_complete(true);
                    msg_t aku = { msg_t::AKU_MKT, &result };
                    receptor->recv(aku);
                }
            }

            void ack(const std::string& name, bool accept)
            {
                auto receptor = find(name);
                REQUIRE(receptor);
                subscription_result_t result;
                result.set_name(name);
                result.set_is_accept(accept);
                msg_t msg = { msg_t::ACK_MKT, &result };
                receptor->recv(msg);
            }

            void push(const market_data_t& data)
            {
                auto receptor = find(data.contract());
                if (receptor)
                {
                    msg_t msg = { msg_t::PUB_MKT, const_cast<market_data_t*>(&data) };
                    receptor->recv(msg);
                }
            }

            int subscribes()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return subscribes_;
            }

            int unsubscribes()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return unsubscribes_;
            }

        private:
            std::shared_ptr<receptor_i> find(const std::string& name)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto it = receptors_.find(name);
                return it == receptors_.end() ? nullptr : it->second;
            }

            const bool accept_;
            const bool auto_ack_;
            std::mutex mutex_;
            std::map<std::string, std::shared_ptr<receptor_i>> receptors_;
            int subscribes_ = 0;
            int unsubscribes_ = 0;
    };

    // 下游（相当于 Ss / map_reducer）：记录 ACK 与收到的 tick。
    class sink_t : public receptor_i
    {
        public:
            virtual void recv(const msg_t& msg) override
            {
                std::lock_guard<std::mutex> lock(mutex_);
                switch (msg.type)
                {
                    case msg_t::ACK_MKT:
                        acks_.push_back(static_cast<const subscription_result_t*>(msg.buf)->is_accept());
                        break;

                    case msg_t::PUB_MKT:
                        ticks_.push_back(*static_cast<const market_data_t*>(msg.buf));
                        break;

                    case msg_t::AKU_MKT:
                        ++akus_;
                        break;

                    default:
                        break;
                }
            }

            std::vector<bool> acks()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return acks_;
            }

            std::vector<market_data_t> ticks()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return ticks_;
            }

            std::vector<int64_t> volumes()
            {
                std::vector<int64_t> result;
                for (const auto& tick : ticks())
                {
                    result.push_back(tick.volume());
                }

                return result;
            }

            int akus()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return akus_;
            }

        private:
            std::mutex mutex_;
            std::vector<bool> acks_;
            std::vector<market_data_t> ticks_;
            int akus_ = 0;
    };

    // 今天（本地时区）hh:mm:ss.ms 的纳秒时间戳，day_offset 用来模拟柜台日期口径不同。
    uint64_t local_ns(int hour, int minute, int second, int millis = 0, int day_offset = 0)
    {
        std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_r(&now, &tm);
        tm.tm_hour = hour;
        tm.tm_min = minute;
        tm.tm_sec = second;
        tm.tm_mday += day_offset;
        tm.tm_isdst = -1;
        return static_cast<uint64_t>(std::mktime(&tm)) * 1000000000ULL + static_cast<uint64_t>(millis) * 1000000ULL;
    }

    market_data_t make_tick(const std::string& contract, uint64_t exchange_ns, int64_t volume, double last, double bid = 0, double ask = 0)
    {
        market_data_t data;
        data.set_contract(contract);
        data.mutable_timestamps()->set_exchange(exchange_ns);
        data.mutable_timestamps()->set_dataserver(0);
        data.set_lastprice(last);
        data.set_volume(volume);
        auto b = data.add_bid();
        b->set_price(bid ? bid : last - 1);
        b->set_volume(1);
        auto a = data.add_ask();
        a->set_price(ask ? ask : last + 1);
        a->set_volume(1);
        return data;
    }

    // 第 i 个 tick：10:00:00 起每 500ms 一个，成交量逐个增加。
    market_data_t nth_tick(const std::string& contract, int i)
    {
        return make_tick(contract, local_ns(10, 0, 0) + static_cast<uint64_t>(i) * 500000000ULL, 100 + i, 3000 + i);
    }

    md_merger_t::options_t test_options()
    {
        md_merger_t::options_t options;
        options.max_clock_skew = milliseconds(0);   // 测试用固定时刻，不和本机时间比
        options.silence_alarm = milliseconds(0);
        return options;
    }

    void subscribe(md_merger_t& merger, const std::string& name, const std::shared_ptr<receptor_i>& receptor)
    {
        subscription_t sub;
        sub.set_name(name);
        msg_t msg = { msg_t::SUB_MKT, &sub };
        merger.send(msg, receptor);
    }

    struct fixture_t
    {
        explicit fixture_t(md_merger_t::options_t options = test_options())
          : primary(std::make_shared<fake_source_t>()),
            backup(std::make_shared<fake_source_t>()),
            merger({ { "primary", primary }, { "backup", backup } }, options),
            sink(std::make_shared<sink_t>())
        {
            subscribe(merger, "rb", sink);
        }

        std::shared_ptr<fake_source_t> primary;
        std::shared_ptr<fake_source_t> backup;
        md_merger_t merger;
        std::shared_ptr<sink_t> sink;
    };
} // namespace

TEST_CASE("md_merger subscribes every source and acks once", "[md_merger]")
{
    fixture_t f;
    REQUIRE(f.primary->subscribes() == 1);
    REQUIRE(f.backup->subscribes() == 1);
    REQUIRE((f.sink->acks() == std::vector<bool>{ true }));

    auto second = std::make_shared<sink_t>();
    subscribe(f.merger, "rb", second);
    REQUIRE(f.primary->subscribes() == 1);
    REQUIRE((second->acks() == std::vector<bool>{ true }));
}

TEST_CASE("md_merger delivers each tick once, from whichever source is first", "[md_merger]")
{
    fixture_t f;
    for (int i = 1; i <= 10; ++i)
    {
        const auto tick = nth_tick("rb", i);
        auto& first = i % 3 == 0 ? f.backup : f.primary;
        auto& second = i % 3 == 0 ? f.primary : f.backup;
        first->push(tick);
        second->push(tick);
    }

    REQUIRE((f.sink->volumes() == std::vector<int64_t>{ 101, 102, 103, 104, 105, 106, 107, 108, 109, 110 }));
    const auto stats = f.merger.stats();
    REQUIRE(stats[0].name == "primary");
    REQUIRE(stats[0].first == 7);
    REQUIRE(stats[0].duplicate == 3);
    REQUIRE(stats[1].first == 3);
    REQUIRE(stats[1].duplicate == 7);
}

TEST_CASE("md_merger keeps delivering from the backup when the primary stops", "[md_merger]")
{
    auto options = test_options();
    options.silence_alarm = milliseconds(40);
    fixture_t f(options);
    for (int i = 1; i <= 5; ++i)
    {
        f.primary->push(nth_tick("rb", i));
        f.backup->push(nth_tick("rb", i));
    }

    // 主路断了，备路继续每 10ms 一个 tick。
    for (int i = 6; i <= 15; ++i)
    {
        std::this_thread::sleep_for(milliseconds(10));
        f.backup->push(nth_tick("rb", i));
    }

    std::vector<int64_t> expected;
    for (int i = 1; i <= 15; ++i)
    {
        expected.push_back(100 + i);
    }

    REQUIRE(f.sink->volumes() == expected);
    REQUIRE(f.merger.stats()[0].silent);
    REQUIRE_FALSE(f.merger.stats()[1].silent);

    // 主路恢复：告警解除，重复的 tick 不会再发一次。
    f.primary->push(nth_tick("rb", 15));
    f.primary->push(nth_tick("rb", 16));
    REQUIRE_FALSE(f.merger.stats()[0].silent);
    REQUIRE(f.sink->volumes().size() == 16);
}

TEST_CASE("md_merger does not raise a silence alarm when the market reopens", "[md_merger]")
{
    auto options = test_options();
    options.silence_alarm = milliseconds(30);
    fixture_t f(options);
    f.primary->push(nth_tick("rb", 1));
    f.backup->push(nth_tick("rb", 1));
    std::this_thread::sleep_for(milliseconds(60));   // 午休：两路都没有行情
    f.primary->push(nth_tick("rb", 2));
    REQUIRE_FALSE(f.merger.stats()[1].silent);
    f.backup->push(nth_tick("rb", 2));
    REQUIRE_FALSE(f.merger.stats()[1].silent);
}

TEST_CASE("md_merger drops ticks older than what was already delivered", "[md_merger]")
{
    fixture_t f;
    for (int i = 1; i <= 5; ++i)
    {
        f.primary->push(nth_tick("rb", i));
    }

    f.backup->push(nth_tick("rb", 3));   // 已下发过：重复
    f.backup->push(make_tick("rb", local_ns(10, 0, 1, 100), 102, 2999));   // 内容不同但更旧：过期
    REQUIRE((f.sink->volumes() == std::vector<int64_t>{ 101, 102, 103, 104, 105 }));
    REQUIRE(f.merger.stats()[1].duplicate == 1);
    REQUIRE(f.merger.stats()[1].stale == 1);
}

TEST_CASE("md_merger orders by total_volume when volume is per-trade", "[md_merger]")
{
    fixture_t f;
    // sipui / remd 和回放样例：volume 是单笔量（会变小），累计量在 total_volume。
    std::vector<market_data_t> ticks;
    for (int i = 0; i < 8; ++i)
    {
        auto tick = make_tick("rb", local_ns(10, 0, 0) + static_cast<uint64_t>(i) * 500000000ULL, 2 + i % 4, 3000 + i);
        tick.set_total_volume(100 + 10 * i);
        ticks.push_back(tick);
    }

    for (const auto& tick : ticks)
    {
        f.primary->push(tick);
        f.backup->push(tick);
    }

    REQUIRE(f.sink->ticks().size() == ticks.size());
    REQUIRE(f.merger.stats()[0].stale + f.merger.stats()[1].stale == 0);
    REQUIRE(f.merger.stats()[1].duplicate == ticks.size());

    auto older = ticks[3];   // 单笔量比上一条大，但累计量更小：仍是旧 tick
    older.set_lastprice(2990);
    f.backup->push(older);
    REQUIRE(f.sink->ticks().size() == ticks.size());
    REQUIRE(f.merger.stats()[1].stale == 1);
}

TEST_CASE("md_merger keeps quote-only updates in the same second", "[md_merger]")
{
    fixture_t f;
    // 郑商所这类只有秒级时间戳的行情：同一秒、成交量不变、只有盘口变化，是两个不同的 tick。
    const auto a = make_tick("rb", local_ns(10, 0, 0), 100, 3000, 2999, 3001);
    const auto b = make_tick("rb", local_ns(10, 0, 0), 100, 3000, 2998, 3001);
    f.primary->push(a);
    f.primary->push(b);
    f.backup->push(a);
    f.backup->push(b);
    REQUIRE(f.sink->ticks().size() == 2);
    REQUIRE(f.sink->ticks()[1].bid(0).price() == 2998);
}

TEST_CASE("md_merger ignores the date when matching ticks across sources", "[md_merger]")
{
    fixture_t f;
    // 夜盘 ActionDay 口径不同：两路同一个 tick 日期差一天，仍是同一个 tick。
    f.primary->push(make_tick("rb", local_ns(21, 30, 0, 0, 0), 500, 3000));
    f.backup->push(make_tick("rb", local_ns(21, 30, 0, 0, 1), 500, 3000));
    f.backup->push(make_tick("rb", local_ns(21, 30, 0, 500, 1), 510, 3001));
    f.primary->push(make_tick("rb", local_ns(21, 30, 0, 500, 0), 510, 3001));
    REQUIRE((f.sink->volumes() == std::vector<int64_t>{ 500, 510 }));
}

TEST_CASE("md_merger keeps order across the night session and a new trading day", "[md_merger]")
{
    fixture_t f;
    f.primary->push(make_tick("rb", local_ns(23, 59, 59, 500), 1000, 3000));
    f.primary->push(make_tick("rb", local_ns(0, 0, 0, 500), 1010, 3001));   // 跨午夜，仍是同一交易日
    f.backup->push(make_tick("rb", local_ns(23, 59, 59, 500), 1000, 3000));
    f.primary->push(make_tick("rb", local_ns(14, 59, 59), 9000, 3100));
    f.primary->push(make_tick("rb", local_ns(21, 0, 0, 500), 10, 3200));    // 新交易日夜盘，成交量从头算
    f.backup->push(make_tick("rb", local_ns(14, 59, 59), 9000, 3100));
    f.backup->push(make_tick("rb", local_ns(21, 0, 0, 500), 10, 3200));
    REQUIRE((f.sink->volumes() == std::vector<int64_t>{ 1000, 1010, 9000, 10 }));
}

TEST_CASE("md_merger recovers when a bad tick poisons the baseline", "[md_merger]")
{
    auto options = test_options();
    options.stall_reset = milliseconds(50);
    fixture_t f(options);
    f.primary->push(nth_tick("rb", 1));
    f.primary->push(make_tick("rb", local_ns(10, 0, 1), 999999999, 3000));   // 坏数据：成交量离谱
    REQUIRE(f.sink->ticks().size() == 2);

    // 主路随后断了，备路的正常 tick 都比坏数据「旧」，先被当成过期丢掉……
    int i = 2;
    const auto deadline = steady_clock::now() + seconds(2);
    while (f.sink->ticks().size() == 2 && steady_clock::now() < deadline)
    {
        f.backup->push(nth_tick("rb", i++));
        std::this_thread::sleep_for(milliseconds(5));
    }

    // ……超过 stall_reset 后重置基准，恢复下发，之后按顺序继续。
    REQUIRE(f.sink->ticks().size() == 3);
    f.backup->push(nth_tick("rb", i));
    const auto volumes = f.sink->volumes();
    REQUIRE(volumes.size() == 4);
    REQUIRE(volumes[3] == volumes[2] + 1);
}

TEST_CASE("md_merger drops ticks whose time is far from the local clock", "[md_merger]")
{
    auto options = test_options();
    options.max_clock_skew = minutes(1);
    fixture_t f(options);
    const uint64_t now_ns = static_cast<uint64_t>(duration_cast<nanoseconds>(system_clock::now().time_since_epoch()).count());
    // 第一条放行：订阅时柜台常补发上一时段的快照。
    f.primary->push(make_tick("rb", now_ns - 3ULL * 3600 * 1000000000ULL, 100, 3000));
    f.primary->push(make_tick("rb", now_ns - 2ULL * 3600 * 1000000000ULL, 110, 3001));   // 时间错得离谱：丢弃
    f.primary->push(make_tick("rb", now_ns, 120, 3002));
    REQUIRE((f.sink->volumes() == std::vector<int64_t>{ 100, 120 }));
    REQUIRE(f.merger.stats()[0].rejected == 1);
}

TEST_CASE("md_merger accepts if any source accepts, rejects only when all reject", "[md_merger]")
{
    auto good = std::make_shared<fake_source_t>(true);
    auto bad = std::make_shared<fake_source_t>(false);
    md_merger_t merger({ { "bad", bad }, { "good", good } }, test_options());
    auto sink = std::make_shared<sink_t>();
    subscribe(merger, "rb", sink);
    REQUIRE((sink->acks() == std::vector<bool>{ true }));

    auto bad2 = std::make_shared<fake_source_t>(false);
    md_merger_t rejecting({ { "bad", bad }, { "bad2", bad2 } }, test_options());
    auto sink2 = std::make_shared<sink_t>();
    subscribe(rejecting, "xx", sink2);
    REQUIRE((sink2->acks() == std::vector<bool>{ false }));

    // 被拒的订阅不会留着：再订阅一次会重新向各路发起。
    subscribe(rejecting, "xx", sink2);
    REQUIRE(bad2->subscribes() == 2);
}

TEST_CASE("md_merger waits for the first accepting source before acking", "[md_merger]")
{
    auto slow = std::make_shared<fake_source_t>(true, false);
    auto slower = std::make_shared<fake_source_t>(true, false);
    md_merger_t merger({ { "slow", slow }, { "slower", slower } }, test_options());
    auto sink = std::make_shared<sink_t>();
    subscribe(merger, "rb", sink);
    REQUIRE(sink->acks().empty());
    slower->ack("rb", true);
    REQUIRE((sink->acks() == std::vector<bool>{ true }));
    slow->ack("rb", true);
    REQUIRE((sink->acks() == std::vector<bool>{ true }));
}

TEST_CASE("md_merger unsubscribes the sources when the last receptor leaves", "[md_merger]")
{
    fixture_t f;
    auto other = std::make_shared<sink_t>();
    subscribe(f.merger, "rb", other);

    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_MKT, &uns };
    f.merger.send(msg, f.sink);
    REQUIRE(f.sink->akus() == 1);
    REQUIRE(f.primary->unsubscribes() == 0);

    f.primary->push(nth_tick("rb", 1));
    REQUIRE(f.sink->ticks().empty());
    REQUIRE(other->ticks().size() == 1);

    f.merger.send(msg, other);
    REQUIRE(other->akus() == 1);
    REQUIRE(f.primary->unsubscribes() == 1);
    REQUIRE(f.backup->unsubscribes() == 1);
}

TEST_CASE("md_merger dedupes order-by-order events by sequence number", "[md_merger]")
{
    fixture_t f;
    for (int seq = 1; seq <= 3; ++seq)
    {
        auto tick = nth_tick("rb", seq);
        tick.mutable_l2_trade()->set_trade_price(3000);
        tick.mutable_l2_trade()->set_trade_qty(1);
        tick.mutable_l2_trade()->set_trade_money(3000);
        tick.mutable_l2_trade()->set_seq_num(seq);
        f.backup->push(tick);
        f.primary->push(tick);
    }

    REQUIRE(f.sink->ticks().size() == 3);
    REQUIRE(f.merger.stats()[1].first == 3);
}

TEST_CASE("md_merger keeps one ordered stream when sources race on two threads", "[md_merger][concurrency]")
{
    fixture_t f;
    const int ticks = 2000;
    // 先在主线程造好 tick：local_ns 用 mktime，多线程并发调用会让 TSan 报 glibc tzset 的误报
    std::vector<market_data_t> data;
    for (int i = 1; i <= ticks; ++i)
    {
        data.push_back(nth_tick("rb", i));
    }

    auto feed = [&](const std::shared_ptr<fake_source_t>& source, int jitter)
    {
        for (int i = 1; i <= ticks; ++i)
        {
            source->push(data[static_cast<size_t>(i - 1)]);
            if (i % jitter == 0) std::this_thread::yield();
        }
    };

    std::thread a(feed, f.primary, 7);
    std::thread b(feed, f.backup, 5);
    a.join();
    b.join();

    const auto volumes = f.sink->volumes();
    REQUIRE(volumes.size() == static_cast<size_t>(ticks));
    for (size_t i = 1; i < volumes.size(); ++i)
    {
        REQUIRE(volumes[i] == volumes[i - 1] + 1);
    }

    const auto stats = f.merger.stats();
    REQUIRE(stats[0].first + stats[1].first == static_cast<uint64_t>(ticks));
}

TEST_CASE("md_merger works on top of two FTDC md adapters", "[md_merger]")
{
    auto primary = std::make_shared<fake::md_exchange_t>();
    auto backup = std::make_shared<fake::md_exchange_t>();
    md_merger_t merger({ { "primary", primary }, { "backup", backup } }, test_options());
    auto sink = std::make_shared<sink_t>();
    subscribe(merger, "rb", sink);

    const auto deadline = steady_clock::now() + seconds(10);
    while (sink->acks().empty() && steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(milliseconds(1));
    }

    REQUIRE((sink->acks() == std::vector<bool>{ true }));
    // FTDC 适配器的 ACK 是逐路异步回来的：等两路都订阅成功再推行情。
    std::this_thread::sleep_for(milliseconds(200));

    for (int i = 1; i <= 50; ++i)
    {
        auto tick = make_tick("rb", local_ns(10, 0, 0) + static_cast<uint64_t>(i) * 500000000ULL, 100 + i, 3000 + i);
        tick.set_max_price(1e9);
        tick.set_min_price(0);
        primary->on_data(tick);
        backup->on_data(tick);
    }

    while (sink->ticks().size() < 50 && steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(milliseconds(1));
    }

    std::this_thread::sleep_for(milliseconds(50));
    const auto volumes = sink->volumes();
    REQUIRE(volumes.size() == 50);
    for (size_t i = 0; i < volumes.size(); ++i)
    {
        REQUIRE(volumes[i] == static_cast<int64_t>(101 + i));
    }

    const auto stats = merger.stats();
    REQUIRE(stats[0].first + stats[1].first == 50);
    REQUIRE(stats[0].duplicate + stats[1].duplicate == 50);
}
