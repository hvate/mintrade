/*
 * engine_t：按角色顺序关停登记的组件，并持有它们的引用到关停结束。
 */

#include <ploutus/runtime/engine_t.h>
#include <ploutus/interface/lifecycle_i.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <catch.hpp>

using namespace std;
using ploutus::runtime::engine_t;
using role_t = ploutus::runtime::engine_t::role_t;

namespace
{
    // 记下关停顺序；可以设成关停时抛异常
    class recorder_t final
    {
        public:
            void record(const string& name)
            {
                lock_guard<mutex> lock(mutex_);
                order_.push_back(name);
            }

            vector<string> order() const
            {
                lock_guard<mutex> lock(mutex_);
                return order_;
            }

        private:
            mutable mutex mutex_;
            vector<string> order_;
    };

    class component_t final : public ploutus::i::lifecycle_i
    {
        public:
            component_t(shared_ptr<recorder_t> recorder, string name, bool throws = false)
              : recorder_(std::move(recorder)), name_(std::move(name)), throws_(throws)
            {
            }

            void shutdown() override
            {
                ++calls;
                recorder_->record(name_);
                if (throws_) throw runtime_error("shutdown failed: " + name_);
            }

            atomic<int> calls{ 0 };

        private:
            shared_ptr<recorder_t> recorder_;
            string name_;
            bool throws_;
    };

    // 不实现 lifecycle_i：engine 只持有引用
    struct plain_t
    {
        int value = 0;
    };
} // namespace

TEST_CASE("engine shuts down roles in order strategy, md, signal, trade, td", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    engine_t engine;
    // 故意打乱登记顺序
    engine.add(role_t::td, make_shared<component_t>(recorder, "td"));
    engine.add(role_t::trade, make_shared<component_t>(recorder, "ts"));
    engine.add(role_t::strategy, make_shared<component_t>(recorder, "strategy"));
    engine.add(role_t::signal, make_shared<component_t>(recorder, "ss"));
    engine.add(role_t::md, make_shared<component_t>(recorder, "md"));
    REQUIRE(engine.size() == 5);

    engine.shutdown();

    REQUIRE((recorder->order() == vector<string>{ "strategy", "md", "ss", "ts", "td" }));
    REQUIRE(engine.is_shut_down());
    REQUIRE(engine.size() == 0);
}

TEST_CASE("engine shuts down components of one role in reverse registration order", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    engine_t engine;
    engine.add(role_t::strategy, make_shared<component_t>(recorder, "first"));
    engine.add(role_t::strategy, make_shared<component_t>(recorder, "second"));
    engine.add(role_t::strategy, make_shared<component_t>(recorder, "third"));

    engine.shutdown();

    REQUIRE((recorder->order() == vector<string>{ "third", "second", "first" }));
}

TEST_CASE("engine shutdown runs once", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    auto component = make_shared<component_t>(recorder, "ts");
    engine_t engine;
    engine.add(role_t::trade, component);
    REQUIRE_FALSE(engine.is_shut_down());

    engine.shutdown();
    engine.shutdown();

    REQUIRE(component->calls == 1);
    REQUIRE(engine.is_shut_down());
}

TEST_CASE("engine shutdown from several threads still stops each component once", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    vector<shared_ptr<component_t>> components;
    engine_t engine;
    for (int i = 0; i < 8; ++i)
    {
        components.push_back(engine.add(role_t::md, make_shared<component_t>(recorder, "md" + to_string(i))));
    }

    vector<thread> threads;
    for (int i = 0; i < 4; ++i)
    {
        threads.emplace_back([&engine] { engine.shutdown(); });
    }
    for (auto& t : threads)
    {
        t.join();
    }

    for (const auto& component : components)
    {
        REQUIRE(component->calls == 1);
    }
    REQUIRE(recorder->order().size() == components.size());
}

TEST_CASE("engine keeps stopping the rest when a component throws", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    engine_t engine;
    engine.add(role_t::strategy, make_shared<component_t>(recorder, "strategy", true));
    engine.add(role_t::md, make_shared<component_t>(recorder, "md", true));
    engine.add(role_t::trade, make_shared<component_t>(recorder, "ts"));

    REQUIRE_NOTHROW(engine.shutdown());

    REQUIRE((recorder->order() == vector<string>{ "strategy", "md", "ts" }));
    REQUIRE(engine.is_shut_down());
}

TEST_CASE("engine destructor shuts down when shutdown was not called", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    auto ts = make_shared<component_t>(recorder, "ts");
    auto strategy = make_shared<component_t>(recorder, "strategy");
    {
        engine_t engine;
        engine.add(role_t::trade, ts);
        engine.add(role_t::strategy, strategy);
    }

    REQUIRE((recorder->order() == vector<string>{ "strategy", "ts" }));
    REQUIRE(ts->calls == 1);
}

TEST_CASE("engine rejects null components and registration after shutdown", "[runtime][engine]")
{
    engine_t engine;
    REQUIRE_THROWS_AS(engine.add(role_t::md, shared_ptr<plain_t>()), const std::invalid_argument&);

    engine.shutdown();
    REQUIRE_THROWS_AS(engine.add(role_t::md, make_shared<plain_t>()), const std::logic_error&);
    REQUIRE(engine.size() == 0);
}

TEST_CASE("engine holds every component until shutdown and releases it afterwards", "[runtime][engine]")
{
    auto recorder = make_shared<recorder_t>();
    weak_ptr<plain_t> plain;
    weak_ptr<component_t> component;
    engine_t engine;
    {
        auto p = engine.add(role_t::signal, make_shared<plain_t>(), "plain");
        p->value = 7;
        plain = p;
        component = engine.add(role_t::trade, make_shared<component_t>(recorder, "ts"), "ts");
    }

    // 调用方的引用都放掉了，engine 还持有
    REQUIRE_FALSE(plain.expired());
    REQUIRE_FALSE(component.expired());
    REQUIRE(engine.size() == 2);

    engine.shutdown();

    REQUIRE(plain.expired());
    REQUIRE(component.expired());
    REQUIRE((recorder->order() == vector<string>{ "ts" }));
}

TEST_CASE("engine role names", "[runtime][engine]")
{
    REQUIRE(string(engine_t::role_name(role_t::strategy)) == "strategy");
    REQUIRE(string(engine_t::role_name(role_t::md)) == "md");
    REQUIRE(string(engine_t::role_name(role_t::signal)) == "signal");
    REQUIRE(string(engine_t::role_name(role_t::trade)) == "trade");
    REQUIRE(string(engine_t::role_name(role_t::td)) == "td");
}
