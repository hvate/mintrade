/*
 * FTDC 行情模板（md_exchange_imp_t）的订阅、补订和通用转换，不依赖任何柜台 SDK：
 *   - 断线（OnFrontDisconnected）后重新登录，断线前订上的合约重新订阅，receptor 不会再收到一次 ACK；
 *   - 登录请求没发出去、被拒、超时没应答的按间隔重发，登录上后照常补订；重试 3 次还不成就放弃，下次重连从头再来；
 *     断线中不重发；启动时登录请求没发出去的也重发；
 *   - 发出去还没回音的订阅重发，应答到了照常 ACK 一次；
 *   - 没断过线的重复登录应答不补订，断线期间退订的合约不补订；
 *   - 同一合约几个 receptor 排着时只发一次订阅，都收到 ACK 和 tick；
 *   - 没人订的合约来了 tick，之后退订时不会被一并退掉；
 *   - 订阅应答：补订失败的合约不再算「已订上」、有人再订或重新登录时重发；补订还没回音时新来的订阅
 *     跟着应答 ACK；ACK 在锁外回，receptor 在 ACK 里退订就不登记、在拒绝里重订会再发给柜台；
 *     不带合约的错误应答不动「订阅中」；
 *   - 通用转换：毫秒补零、日期字段不带结尾、数组字段的五档；
 *   - receptor 在 PUB_MKT / ACK / 拒绝里抛异常只记日志，不影响别的 receptor 和后面的 tick，ACK 里抛的照常登记；
 *   - 一个 tick 只转换一次、按登记顺序推给各 receptor；慢 receptor 堵满分发队列时柜台回调线程等着，tick 不丢不乱；
 *   - 分发线程一直忙等或先忙等再睡时，tick 照样按顺序送到，关停能返回；
 *   - 配置了不存在的核时忽略、照常收行情；API 工厂为空或返回空指针时构造函数抛异常。
 */

#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/utils/cstr_copy.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <stdexcept>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <catch.hpp>

using namespace ploutus::exchange::ftdc;
using ploutus::i::receptor_i;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;

namespace
{
    struct data_t
    {
        char InstrumentID[31];
        double LastPrice;
    };

    struct instr_t
    {
        char InstrumentID[31];
    };

    struct rsp_t
    {
        int ErrorID;
        char ErrorMsg[81];
    };

    struct login_req_t
    {
        char BrokerID[11];
        char UserID[16];
        char Password[41];
    };

    struct login_rsp_t
    {
    };

    class spi_t
    {
        public:
            virtual ~spi_t() {}
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int) = 0;
            virtual void OnRspUserLogin(login_rsp_t*, rsp_t*, int, bool) = 0;
            virtual void OnRspSubMarketData(instr_t*, rsp_t*, int, bool) = 0;
            virtual void OnRtnDepthMarketData(data_t*) = 0;
    };

    // ReqUserLogin 怎么回：成功、没发出去（返回 -2）、被拒（ErrorID 3）、发出去了一直不应答
    enum class login_t { ok, not_sent, rejected, silent };

    // API 对象由模板 Release，状态放在外面；订阅线程会调 API，读写都加锁
    struct api_state_t
    {
        std::vector<std::vector<std::string>> subscriptions()
        {
            std::lock_guard<std::mutex> lock(mutex);
            return subscribes;
        }

        // 接下来几次 ReqUserLogin 依次怎么回，用完了都回成功
        void script_logins(std::initializer_list<login_t> results)
        {
            std::lock_guard<std::mutex> lock(mutex);
            logins.assign(results);
        }

        size_t login_count()
        {
            std::lock_guard<std::mutex> lock(mutex);
            return login_calls;
        }

        size_t answers()
        {
            std::lock_guard<std::mutex> lock(mutex);
            return answered;
        }

        std::mutex mutex;
        std::vector<std::vector<std::string>> subscribes;   // 每次 SubscribeMarketData 的合约
        std::vector<std::string> unsubscribes;
        bool answer = true;                                 // SubscribeMarketData 里是否同步回应答
        std::set<std::string> reject;                       // 同步应答时回失败的合约
        size_t answered = 0;                                // 已回完的逐合约应答
        std::deque<login_t> logins;                         // 见 script_logins
        size_t login_calls = 0;                             // ReqUserLogin 调了几次（含启动时那次）
        spi_t* spi = nullptr;
    };

    class api_t
    {
        public:
            explicit api_t(api_state_t& state) : state_(state) {}

            void RegisterSpi(spi_t* spi) { state_.spi = spi; }
            void RegisterFront(char*) {}
            void Release() { delete this; }

            // 像 CTP：连接回调在 API 自己的线程上（模板会把这个线程绑到一个 CPU 上，不能用测试线程）
            void Init()
            {
                std::thread([this] { state_.spi->OnFrontConnected(); }).join();
            }

            int ReqUserLogin(login_req_t*, int)
            {
                login_t result = login_t::ok;
                {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    ++state_.login_calls;
                    if (!state_.logins.empty())
                    {
                        result = state_.logins.front();
                        state_.logins.pop_front();
                    }
                }

                if (result == login_t::not_sent) return -2;

                if (result == login_t::silent) return 0;

                login_rsp_t login = {};
                rsp_t rsp = {};
                rsp.ErrorID = result == login_t::rejected ? 3 : 0;
                state_.spi->OnRspUserLogin(&login, &rsp, 0, true);
                return 0;
            }

            int SubscribeMarketData(char* ids[], int count)
            {
                bool answer = false;
                std::set<std::string> reject;
                {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.subscribes.emplace_back(ids, ids + count);
                    answer = state_.answer;
                    reject = state_.reject;
                }

                for (int i = 0; answer && i < count; ++i)
                {
                    instr_t instr = {};
                    ploutus::utils::copy_cstr(instr.InstrumentID, ids[i]);
                    rsp_t rsp = {};
                    rsp.ErrorID = reject.count(ids[i]) != 0 ? 1 : 0;
                    state_.spi->OnRspSubMarketData(&instr, &rsp, 0, i == count - 1);
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    ++state_.answered;
                }
                return 0;
            }

            int UnSubscribeMarketData(char* ids[], int count)
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.unsubscribes.insert(state_.unsubscribes.end(), ids, ids + count);
                return 0;
            }

        private:
            api_state_t& state_;
    };

    struct converter_t
    {
        // 转换了几次（所有实例合计）
        static std::atomic<int>& calls()
        {
            static std::atomic<int> count{ 0 };
            return count;
        }

        void operator()(market_data_t& to, const data_t& from, uint64_t)
        {
            ++calls();
            to.set_contract(from.InstrumentID);
            to.set_lastprice(from.LastPrice);
        }
    };

    typedef md_exchange_imp_t<api_t, spi_t, login_req_t, login_rsp_t, instr_t, data_t, rsp_t, converter_t> imp_t;

    class fake_md_t : public imp_t
    {
        public:
            explicit fake_md_t(api_state_t& state)
              : imp_t("tcp://fake", "broker", "user", "password", 1, {}, {}, [&state] { return new api_t(state); })
            {
            }

            fake_md_t(api_state_t& state, const std::vector<uint32_t>& host_affinity, const std::vector<uint32_t>& worker_affinity)
              : imp_t("tcp://fake", "broker", "user", "password", 1, host_affinity, worker_affinity, [&state] { return new api_t(state); })
            {
            }

            fake_md_t(api_state_t& state, const md_dispatch_options_t& dispatch)
              : imp_t("tcp://fake", "broker", "user", "password", dispatch, [&state] { return new api_t(state); })
            {
            }

            // 分发线程会调 handle_task：先停掉再析构
            ~fake_md_t()
            {
                shutdown();
            }

            // 登录重试改短：间隔 100、200、400 毫秒，200 毫秒没应答算超时。构造函数里还是模板默认的（2、4、8 秒）
            login_retry_policy_t login_retry_policy() const override
            {
                login_retry_policy_t policy;
                policy.first_delay = std::chrono::milliseconds(100);
                policy.answer_timeout = std::chrono::milliseconds(200);
                return policy;
            }

            // API 自动重连：在 API 线程上回调连上 → 模板重新登录
            void reconnect()
            {
                std::thread([this] { OnFrontConnected(); }).join();
            }

            void tick(const std::string& contract, double price)
            {
                data_t data = {};
                ploutus::utils::copy_cstr(data.InstrumentID, contract);
                data.LastPrice = price;
                OnRtnDepthMarketData(&data);
            }
    };

    // ACK 在订阅线程上回，tick 在分发线程上回：加锁收集
    struct sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (msg.type == msg_t::ACK_MKT)
            {
                const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                acks.push_back(result.name() + (result.is_accept() ? ":ok" : ":rejected"));
            }
            else if (msg.type == msg_t::PUB_MKT)
            {
                ticks.push_back(static_cast<const market_data_t*>(msg.buf)->lastprice());
            }
        }

        std::vector<std::string> ack_list()
        {
            std::lock_guard<std::mutex> lock(mutex);
            return acks;
        }

        std::vector<double> tick_list()
        {
            std::lock_guard<std::mutex> lock(mutex);
            return ticks;
        }

        std::mutex mutex;
        std::vector<std::string> acks;
        std::vector<double> ticks;
    };

    void subscribe(fake_md_t& md, const std::shared_ptr<receptor_i>& receptor, const std::string& contract)
    {
        subscription_t subscription;
        subscription.set_name(contract);
        msg_t msg = { msg_t::SUB_MKT, &subscription };
        md.send(msg, receptor);
    }

    void unsubscribe(fake_md_t& md, const std::shared_ptr<receptor_i>& receptor)
    {
        unsubscription_t unsubscription;
        msg_t msg = { msg_t::UNS_MKT, &unsubscription };
        md.send(msg, receptor);
    }

    // 订阅线程每秒醒一次去发订阅：最多等 3 秒
    template <typename pred_t>
    bool wait_until(pred_t done)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!done())
        {
            if (std::chrono::steady_clock::now() > deadline) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    typedef std::vector<std::vector<std::string>> batches_t;
}

TEST_CASE("ftdc md: contracts subscribed before a disconnect are subscribed again after login", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();

    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));
    CHECK(sink->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));

    // 没断过线的登录应答（有的包装层会多次回调）不补订
    login_rsp_t login = {};
    rsp_t ok = {};
    md.OnRspUserLogin(&login, &ok, 0, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(api.subscriptions().size() == 1);

    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 2; }));
    CHECK(api.subscriptions() == (batches_t{ { "rb2610" }, { "rb2610" } }));
    CHECK(sink->ack_list().size() == 1);   // 策略早已收到 ACK，补订不再回

    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return sink->tick_list().size() == 1; }));
    CHECK(sink->tick_list()[0] == 3500.0);
}

TEST_CASE("ftdc md: a login not sent or rejected after a reconnect is retried and the contracts are resubscribed", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    // 重连后第一次登录请求没发出去，第二次被拒，第三次成功（间隔 100、200 毫秒）
    api.script_logins({ login_t::not_sent, login_t::rejected });
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 2; }));
    CHECK(api.login_count() == 4);   // 启动 1 次 + 重连后 3 次
    CHECK(api.subscriptions() == (batches_t{ { "rb2610" }, { "rb2610" } }));
    CHECK(sink->ack_list().size() == 1);

    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return sink->tick_list().size() == 1; }));
}

TEST_CASE("ftdc md: a login left unanswered is sent again after the answer timeout", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    api.script_logins({ login_t::silent });
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 2; }));
    CHECK(api.login_count() == 3);
}

TEST_CASE("ftdc md: login gives up after three retries and starts over at the next reconnect", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    // 重连后 1 次 + 重试 3 次都被拒，之后不再发
    api.script_logins({ login_t::rejected, login_t::rejected, login_t::rejected, login_t::rejected });
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.login_count() == 5; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    CHECK(api.login_count() == 5);
    CHECK(api.subscriptions().size() == 1);

    // 柜台 API 再次重连：从头登录，成功后补订
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 2; }));
    CHECK(api.login_count() == 6);
    CHECK(sink->ack_list().size() == 1);
}

TEST_CASE("ftdc md: a failed login is not retried while the front is disconnected", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);

    // 被拒后 100 毫秒才重发，这之前就断了线：断线中不发，等重连
    api.script_logins({ login_t::rejected });
    md.OnFrontDisconnected(4097);
    md.reconnect();
    md.OnFrontDisconnected(4097);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    CHECK(api.login_count() == 2);

    md.reconnect();
    CHECK(api.login_count() == 3);
}

TEST_CASE("ftdc md: a startup login that is not sent is sent again before the constructor returns", "[ftdc][md]")
{
    api_state_t api;
    api.script_logins({ login_t::not_sent });   // 构造函数里用模板默认的间隔：2 秒后重发
    fake_md_t md(api);
    CHECK(api.login_count() == 2);

    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));
}

TEST_CASE("ftdc md: a subscription unanswered before the disconnect is sent again and acknowledged once", "[ftdc][md]")
{
    api_state_t api;
    api.answer = false;   // 发出去了，断线前没等到应答
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();

    subscribe(md, sink, "ag2612");
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 1; }));
    CHECK(sink->ack_list().empty());

    md.OnFrontDisconnected(4097);
    {
        std::lock_guard<std::mutex> lock(api.mutex);
        api.answer = true;
    }
    md.reconnect();
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));
    CHECK(sink->ack_list() == (std::vector<std::string>{ "ag2612:ok" }));
    CHECK(api.subscriptions() == (batches_t{ { "ag2612" }, { "ag2612" } }));
}

TEST_CASE("ftdc md: a contract unsubscribed while disconnected is not subscribed again", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();

    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    md.OnFrontDisconnected(4097);
    unsubscribe(md, sink);
    {
        std::lock_guard<std::mutex> lock(api.mutex);
        CHECK(api.unsubscribes == (std::vector<std::string>{ "rb2610" }));
    }

    md.reconnect();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(api.subscriptions().size() == 1);
}

TEST_CASE("ftdc md: a contract queued by two receptors is sent once and both are acknowledged", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto first = std::make_shared<sink_t>();
    auto second = std::make_shared<sink_t>();

    // 订阅线程每秒才发一次：两个都排在「待订阅」里（万一中间发了一次，第二个走「已订上」直接 ACK，结果一样）
    subscribe(md, first, "rb2610");
    subscribe(md, second, "rb2610");
    REQUIRE(wait_until([&] { return first->ack_list().size() == 1 && second->ack_list().size() == 1; }));
    CHECK(api.subscriptions() == (batches_t{ { "rb2610" } }));
    CHECK(first->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));
    CHECK(second->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));

    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return first->tick_list().size() == 1 && second->tick_list().size() == 1; }));
    CHECK(first->tick_list()[0] == 3500.0);
    CHECK(second->tick_list()[0] == 3500.0);
}

TEST_CASE("ftdc md: ticks for contracts nobody subscribed are not unsubscribed later", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();

    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    // 组播行情什么合约都推；退订后还在路上的 tick 也是这样
    md.tick("ag2612", 6000.0);
    unsubscribe(md, sink);
    std::lock_guard<std::mutex> lock(api.mutex);
    CHECK(api.unsubscribes == (std::vector<std::string>{ "rb2610" }));
}

namespace
{
    void answer(fake_md_t& md, const std::string& contract, int error)
    {
        instr_t instr = {};
        ploutus::utils::copy_cstr(instr.InstrumentID, contract);
        rsp_t rsp = {};
        rsp.ErrorID = error;
        md.OnRspSubMarketData(&instr, &rsp, 0, true);
    }

    void reject(api_state_t& api, const std::string& contract)
    {
        std::lock_guard<std::mutex> lock(api.mutex);
        if (contract.empty())
        {
            api.reject.clear();
        }
        else
        {
            api.reject.insert(contract);
        }
    }

    // 订阅成功的 ACK 里就退订
    struct quitter_t : sink_t, std::enable_shared_from_this<quitter_t>
    {
        explicit quitter_t(fake_md_t& md) : md(md) {}

        void recv(const msg_t& msg) override
        {
            sink_t::recv(msg);
            if (msg.type == msg_t::ACK_MKT && static_cast<const subscription_result_t*>(msg.buf)->is_accept())
            {
                unsubscribe(md, shared_from_this());
            }
            else if (msg.type == msg_t::AKU_MKT)
            {
                std::lock_guard<std::mutex> lock(mutex);
                complete.push_back(static_cast<const ploutus::protobuf::unsubscription_result_t*>(msg.buf)->is_complete());
            }
        }

        fake_md_t& md;
        std::vector<bool> complete;
    };

    // 订阅被拒的 ACK 里马上重订一次
    struct retrier_t : sink_t, std::enable_shared_from_this<retrier_t>
    {
        explicit retrier_t(fake_md_t& md) : md(md) {}

        void recv(const msg_t& msg) override
        {
            sink_t::recv(msg);
            if (msg.type != msg_t::ACK_MKT) return;

            const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
            if (!result.is_accept() && retries_left > 0)
            {
                --retries_left;
                subscribe(md, shared_from_this(), result.name());
            }
        }

        fake_md_t& md;
        int retries_left = 1;   // 只在 ACK 里读写，ACK 一个接一个回
    };
}

TEST_CASE("ftdc md: a contract whose resubscription failed is sent again when someone subscribes it", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto first = std::make_shared<sink_t>();
    subscribe(md, first, "rb2610");
    REQUIRE(wait_until([&] { return first->ack_list().size() == 1; }));

    reject(api, "rb2610");
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.answers() == 2; }));   // 补订发出去、被拒
    reject(api, "");

    // 不再当成「已订上」直接 ACK：真的发给柜台，应答到了才 ACK
    auto second = std::make_shared<sink_t>();
    subscribe(md, second, "rb2610");
    REQUIRE(wait_until([&] { return second->ack_list().size() == 1; }));
    CHECK(second->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));
    CHECK(api.subscriptions() == (batches_t{ { "rb2610" }, { "rb2610" }, { "rb2610" } }));
    CHECK(first->ack_list().size() == 1);

    // 原来登记的 receptor 还在，重新订上后照常收 tick
    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return first->tick_list().size() == 1 && second->tick_list().size() == 1; }));
}

TEST_CASE("ftdc md: a contract whose resubscription failed is resubscribed at the next login", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    reject(api, "rb2610");
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.answers() == 2; }));
    reject(api, "");

    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.answers() == 3; }));
    CHECK(api.subscriptions() == (batches_t{ { "rb2610" }, { "rb2610" }, { "rb2610" } }));
    CHECK(sink->ack_list().size() == 1);

    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return sink->tick_list().size() == 1; }));
}

TEST_CASE("ftdc md: a subscription made while the resubscription is unanswered waits for that answer", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto first = std::make_shared<sink_t>();
    subscribe(md, first, "rb2610");
    REQUIRE(wait_until([&] { return first->ack_list().size() == 1; }));

    {
        std::lock_guard<std::mutex> lock(api.mutex);
        api.answer = false;
    }
    md.OnFrontDisconnected(4097);
    md.reconnect();
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 2; }));

    auto second = std::make_shared<sink_t>();
    subscribe(md, second, "rb2610");
    CHECK(second->ack_list().empty());   // 补订可能失败，不能先回成功

    answer(md, "rb2610", 1);
    CHECK(second->ack_list() == (std::vector<std::string>{ "rb2610:rejected" }));
}

TEST_CASE("ftdc md: a receptor that unsubscribes inside its ACK is not registered", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto quitter = std::make_shared<quitter_t>(md);
    auto watcher = std::make_shared<sink_t>();

    subscribe(md, quitter, "rb2610");
    subscribe(md, watcher, "ag2612");
    REQUIRE(wait_until([&] { return watcher->ack_list().size() == 1; }));
    REQUIRE(wait_until([&] { std::lock_guard<std::mutex> lock(quitter->mutex); return quitter->complete.size() == 1; }));
    CHECK(quitter->complete[0]);
    CHECK(quitter->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));
    {
        std::lock_guard<std::mutex> lock(api.mutex);
        CHECK(api.unsubscribes == (std::vector<std::string>{ "rb2610" }));
    }

    // 只有一个分发线程，按顺序处理：watcher 收到后面那条，前面那条已经处理完
    md.tick("rb2610", 3500.0);
    md.tick("ag2612", 6000.0);
    REQUIRE(wait_until([&] { return watcher->tick_list().size() == 1; }));
    CHECK(quitter->tick_list().empty());
}

TEST_CASE("ftdc md: a receptor that subscribes again inside a rejection is sent to the counter again", "[ftdc][md]")
{
    api_state_t api;
    reject(api, "rb2610");
    fake_md_t md(api);
    auto retrier = std::make_shared<retrier_t>(md);

    subscribe(md, retrier, "rb2610");
    REQUIRE(wait_until([&] { return retrier->ack_list().size() == 2; }));
    CHECK(retrier->ack_list() == (std::vector<std::string>{ "rb2610:rejected", "rb2610:rejected" }));
    CHECK(api.subscriptions() == (batches_t{ { "rb2610" }, { "rb2610" } }));
}

TEST_CASE("ftdc md: an error response without an instrument leaves pending subscriptions waiting", "[ftdc][md]")
{
    api_state_t api;
    api.answer = false;
    fake_md_t md(api);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return api.subscriptions().size() == 1; }));

    rsp_t error = {};
    error.ErrorID = 1;
    md.OnRspSubMarketData(nullptr, &error, 0, true);
    CHECK(sink->ack_list().empty());

    answer(md, "rb2610", 0);
    CHECK(sink->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));
}

namespace
{
    // 五档用数组字段的快照（通用 to_l5_market_data_t 的取法）
    struct depth_t
    {
        char InstrumentID[31];
        char TradingDay[8];     // 8 位日期填满、不留结尾
        char ActionDay[9];
        char UpdateTime[9];
        int UpdateMillisec;
        double LastPrice;
        int Volume;
        double BidPrice1;
        int BidVolume1;
        double AskPrice1;
        int AskVolume1;
        double BidPrice[5];
        int BidVolume[5];
        double AskPrice[5];
        int AskVolume[5];
    };
}

TEST_CASE("ftdc md: generic converters pad milliseconds and map array depth levels", "[ftdc][md]")
{
    depth_t raw = {};
    ploutus::utils::copy_cstr(raw.InstrumentID, "rb2610");
    std::memcpy(raw.TradingDay, "20261214", 8);
    ploutus::utils::copy_cstr(raw.ActionDay, "20261213");
    ploutus::utils::copy_cstr(raw.UpdateTime, "21:00:01");
    raw.UpdateMillisec = 7;
    raw.LastPrice = 3500.0;
    raw.BidPrice1 = 3499.0;
    raw.AskPrice1 = 3501.0;
    for (int level = 0; level < 5; ++level)
    {
        raw.BidPrice[level] = 3499.0 - level;
        raw.BidVolume[level] = 10 + level;
        raw.AskPrice[level] = 3501.0 + level;
        raw.AskVolume[level] = 20 + level;
    }

    CHECK(md_traits<depth_t>::to_time(raw) == "21:00:01.007");
    raw.UpdateMillisec = 250;
    CHECK(md_traits<depth_t>::to_time(raw) == "21:00:01.250");
    CHECK(md_traits<depth_t>::to_date(raw) == "20261213");
    CHECK(md_day_traits<depth_t>::to_trade_day(raw) == "20261214");

    market_data_t md;
    to_l5_market_data_t<depth_t>{}(md, raw, 42);
    CHECK(md.contract() == "rb2610");
    CHECK(md.tradingday() == "20261214");
    CHECK(md.timestamps().dataserver() == 42);
    CHECK(md.timestamps().exchange()
        == ploutus::time::calendar_time_t("20261213", "21:00:01.250").nano_since_epoch());
    REQUIRE(md.bid_size() == 5);
    REQUIRE(md.ask_size() == 5);
    CHECK(md.bid(0).price() == 3499.0);
    CHECK(md.bid(4).price() == 3495.0);
    CHECK(md.bid(4).volume() == 14);
    CHECK(md.ask(4).price() == 3505.0);
    CHECK(md.ask(4).volume() == 24);

    // 再转一次：档位复用，不会越转越多
    to_l5_market_data_t<depth_t>{}(md, raw, 43);
    CHECK(md.bid_size() == 5);
    CHECK(md.ask_size() == 5);
}

namespace
{
    // 收到 throw_on 类型的消息时先记下、再抛异常
    struct thrower_t : sink_t
    {
        explicit thrower_t(int throw_on) : throw_on(throw_on) {}

        void recv(const msg_t& msg) override
        {
            sink_t::recv(msg);
            if (msg.type == throw_on) throw std::runtime_error("receptor failed");
        }

        int throw_on;
    };

    // 慢 receptor：第一条 tick 进来后停住，等测试放行
    struct stuck_t : sink_t
    {
        void recv(const msg_t& msg) override
        {
            sink_t::recv(msg);
            if (msg.type != msg_t::PUB_MKT) return;

            std::unique_lock<std::mutex> lock(gate_mutex);
            entered = true;
            gate_cv.notify_all();
            gate_cv.wait(lock, [this] { return released; });
        }

        void wait_entered()
        {
            std::unique_lock<std::mutex> lock(gate_mutex);
            gate_cv.wait(lock, [this] { return entered; });
        }

        void release()
        {
            {
                std::lock_guard<std::mutex> lock(gate_mutex);
                released = true;
            }
            gate_cv.notify_all();
        }

        std::mutex gate_mutex;
        std::condition_variable gate_cv;
        bool entered = false;
        bool released = false;
    };

    std::vector<double> prices_from(double first, int count)
    {
        std::vector<double> prices;
        for (int i = 0; i < count; ++i)
        {
            prices.push_back(first + i);
        }
        return prices;
    }
}

TEST_CASE("ftdc md: a receptor that throws on a tick does not stop the others or later ticks", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto thrower = std::make_shared<thrower_t>(msg_t::PUB_MKT);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, thrower, "rb2610");
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return thrower->ack_list().size() == 1 && sink->ack_list().size() == 1; }));

    // 订阅线程可能在两次订阅之间醒来，谁先登记不一定：两边都等收齐
    md.tick("rb2610", 3500.0);
    md.tick("rb2610", 3501.0);
    REQUIRE(wait_until([&] { return thrower->tick_list().size() == 2 && sink->tick_list().size() == 2; }));
    CHECK(thrower->tick_list() == prices_from(3500.0, 2));
    CHECK(sink->tick_list() == prices_from(3500.0, 2));
}

TEST_CASE("ftdc md: a receptor that throws in its ACK is still registered", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto thrower = std::make_shared<thrower_t>(msg_t::ACK_MKT);
    auto sink = std::make_shared<sink_t>();

    // ACK 在订阅线程上回（API 在 SubscribeMarketData 里同步应答）：异常漏出去进程就 terminate
    subscribe(md, thrower, "rb2610");
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return thrower->ack_list().size() == 1 && sink->ack_list().size() == 1; }));
    CHECK(sink->ack_list() == (std::vector<std::string>{ "rb2610:ok" }));

    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return thrower->tick_list().size() == 1 && sink->tick_list().size() == 1; }));
}

TEST_CASE("ftdc md: a receptor that throws in a rejection does not stop the others", "[ftdc][md]")
{
    api_state_t api;
    reject(api, "rb2610");
    fake_md_t md(api);
    auto thrower = std::make_shared<thrower_t>(msg_t::ACK_MKT);
    auto sink = std::make_shared<sink_t>();
    subscribe(md, thrower, "rb2610");
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return thrower->ack_list().size() == 1 && sink->ack_list().size() == 1; }));
    CHECK(thrower->ack_list() == (std::vector<std::string>{ "rb2610:rejected" }));
    CHECK(sink->ack_list() == (std::vector<std::string>{ "rb2610:rejected" }));
}

TEST_CASE("ftdc md: one tick is converted once and pushed to every receptor of its contract in order", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto first = std::make_shared<sink_t>();
    auto second = std::make_shared<sink_t>();
    subscribe(md, first, "rb2610");
    subscribe(md, second, "rb2610");
    REQUIRE(wait_until([&] { return first->ack_list().size() == 1 && second->ack_list().size() == 1; }));

    const int before = converter_t::calls().load();
    for (int i = 0; i < 50; ++i)
    {
        md.tick("rb2610", 3500.0 + i);
    }

    REQUIRE(wait_until([&] { return first->tick_list().size() == 50 && second->tick_list().size() == 50; }));
    CHECK(converter_t::calls().load() - before == 50);
    CHECK(first->tick_list() == prices_from(3500.0, 50));
    CHECK(second->tick_list() == prices_from(3500.0, 50));
}

TEST_CASE("ftdc md: a slow receptor blocks the md callback thread without losing or reordering ticks", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api);
    auto slow = std::make_shared<stuck_t>();
    subscribe(md, slow, "rb2610");
    REQUIRE(wait_until([&] { return slow->ack_list().size() == 1; }));

    const int total = static_cast<int>(kMdDispatchCapacity) + 200;
    std::atomic<int> sent{ 0 };
    std::thread feeder([&] {
        for (int i = 0; i < total; ++i)
        {
            md.tick("rb2610", i);
            ++sent;
        }
    });

    // 不管下面哪一步失败，都先放行、等喂数据的线程退出
    struct finish_t
    {
        stuck_t& slow;
        std::thread& feeder;
        ~finish_t()
        {
            slow.release();
            if (feeder.joinable()) feeder.join();
        }
    } finish{ *slow, feeder };

    // 第一条让分发线程停在 receptor 里，随后 kMdDispatchCapacity 条排满队列，再下一条的推送就堵在柜台回调线程上
    slow->wait_entered();
    const int queued = static_cast<int>(kMdDispatchCapacity) + 1;
    REQUIRE(wait_until([&] { return sent.load() >= queued; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(sent.load() == queued);

    slow->release();
    feeder.join();
    REQUIRE(wait_until([&] { return static_cast<int>(slow->tick_list().size()) == total; }));
    CHECK(slow->tick_list() == prices_from(0.0, total));
}

TEST_CASE("ftdc md: busy-spin and spin-then-sleep dispatch deliver every tick in order and shut down", "[ftdc][md]")
{
    for (const int64_t spin_us : { int64_t(-1), int64_t(200) })
    {
        CAPTURE(spin_us);
        api_state_t api;
        md_dispatch_options_t dispatch;
        dispatch.threads = 2;
        dispatch.spin_us = spin_us;
        fake_md_t md(api, dispatch);
        auto first = std::make_shared<sink_t>();
        auto second = std::make_shared<sink_t>();
        subscribe(md, first, "rb2610");
        subscribe(md, second, "hc2610");
        REQUIRE(wait_until([&] { return first->ack_list().size() == 1 && second->ack_list().size() == 1; }));

        const int total = 3000;
        for (int i = 0; i < total; ++i)
        {
            md.tick("rb2610", i);
            md.tick("hc2610", i);

            // 隔一阵停一下，让分发线程空下来、走到忙等或睡下的分支
            if (i % 500 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }

        REQUIRE(wait_until([&] { return static_cast<int>(first->tick_list().size()) == total && static_cast<int>(second->tick_list().size()) == total; }));
        CHECK(first->tick_list() == prices_from(0.0, total));
        CHECK(second->tick_list() == prices_from(0.0, total));
        md.shutdown();
    }
}

TEST_CASE("ftdc md: configured cores that do not exist are ignored", "[ftdc][md]")
{
    api_state_t api;
    fake_md_t md(api, { 100000 }, { 100000, 100001 });
    auto sink = std::make_shared<sink_t>();
    subscribe(md, sink, "rb2610");
    REQUIRE(wait_until([&] { return sink->ack_list().size() == 1; }));

    md.tick("rb2610", 3500.0);
    REQUIRE(wait_until([&] { return sink->tick_list().size() == 1; }));
}

TEST_CASE("ftdc md: an api factory that is empty or returns null makes the constructor throw", "[ftdc][md]")
{
    CHECK_THROWS_AS(imp_t("tcp://fake", "broker", "user", "password", 1, {}, {}, [] { return static_cast<api_t*>(nullptr); }), const std::runtime_error&);
    CHECK_THROWS_AS(imp_t("tcp://fake", "broker", "user", "password", 1, {}, {}, std::function<api_t*()>()), const std::invalid_argument&);
}
