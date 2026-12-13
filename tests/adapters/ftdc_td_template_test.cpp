/*
 * FTDC 交易模板（td_exchange_imp_t）的通用约定，不依赖任何柜台 SDK：
 *   - 下单 / 撤单 API 同步返回非 0（请求没发出去）时转成 REJECT / CANCEL_REJECTED 回报；
 *   - 断线（OnFrontDisconnected）由模板推 TD_SESSION DISCONNECTED，重连后再推 CONNECTED / LOGGED_IN；
 *     柜台 API 不会自己重连的，由模板的重连线程反复重新登录，直到成功或 shutdown；
 *   - local_id 由适配器的单号解析钩子得出，委托离开在途跟踪时通知适配器；
 *   - 查询结果缓冲由模板登记，适配器回调往里追加，最后一包按成功 / 失败交付。
 */

#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <ploutus/utils/cstr_copy.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <catch.hpp>

using namespace ploutus::exchange::ftdc;
using ploutus::i::receptor_i;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_customercapital_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::td_session_t;

namespace
{
    struct req_login_t
    {
        char BrokerID[20];
        char UserID[20];
        char Password[20];
    };

    struct rsp_login_t
    {
    };

    struct rsp_t
    {
        int ErrorID;
        char ErrorMsg[20];
    };

    struct order_t
    {
        char BrokerID[20];
        char InvestorID[20];
        char UserID[20];
        uint64_t Ref;
    };

    struct action_t
    {
        char BrokerID[20];
        char InvestorID[20];
        char UserID[20];
        uint64_t Ref;
        char SysID[20];
    };

    struct order_status_t
    {
        uint64_t Ref;
        char SysID[20];
        int Status;
        bool Done;
    };

    struct trade_t
    {
        uint64_t Ref;
        uint64_t Volume;
        double Price;
    };

    class spi_t
    {
        public:
            virtual ~spi_t() {}
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int) = 0;
            virtual void OnRspUserLogin(rsp_login_t*, rsp_t*, int, bool) = 0;
            virtual void OnRspOrderAction(action_t*, rsp_t*, int, bool) = 0;
            virtual void OnRspOrderInsert(order_t*, rsp_t*, int, bool) = 0;
            virtual void OnRtnTrade(trade_t*) = 0;
            virtual void OnRtnOrder(order_status_t*) = 0;
    };

    // 测试控制的 API 返回码与调用计数；API 对象由模板 Release，所以状态放在外面
    struct api_state_t
    {
        int insert_rc = 0;
        int action_rc = 0;
        int query_rc = 0;
        int login_rc = 0;                       // ReqUserLogin 同步返回码；非 0 时不回调
        std::atomic<int> login_failures{ 0 };   // 接下来这么多次登录应答带错误码
        bool reconnect = false;                 // 像 XTP / REM：API 断线后不会自己重连
        std::atomic<int> reconnects{ 0 };       // 模板调 do_reconnect 的次数
        int inserts = 0;
        int actions = 0;
        uint64_t last_action_ref = 0;
        std::vector<int> queries;          // 发出的查询请求号
        std::vector<uint64_t> forgotten;   // 模板通知离开跟踪的 local_id
    };

    class api_t
    {
        public:
            explicit api_t(api_state_t& state) : state_(state) {}

            int ReqUserLogin(req_login_t*, int)
            {
                if (state_.login_rc != 0)
                {
                    return state_.login_rc;
                }

                rsp_login_t rsp_login = {};
                rsp_t rsp = {};
                if (state_.login_failures > 0)
                {
                    --state_.login_failures;
                    rsp.ErrorID = 3;
                }
                spi_->OnRspUserLogin(&rsp_login, &rsp, 0, true);
                return 0;
            }

            void RegisterSpi(spi_t* spi) { spi_ = spi; }
            void RegisterFront(char*) {}
            void SubscribePrivateTopic(int) {}
            void SubscribePublicTopic(int) {}
            void Init() { spi_->OnFrontConnected(); }
            void Release() { delete this; }

            int ReqOrderInsert(order_t*, int)
            {
                ++state_.inserts;
                return state_.insert_rc;
            }

            int ReqOrderAction(action_t* action, int)
            {
                ++state_.actions;
                state_.last_action_ref = action->Ref;
                return state_.action_rc;
            }

        private:
            api_state_t& state_;
            spi_t* spi_ = nullptr;
    };

    typedef td_exchange_imp_t<api_t, spi_t, req_login_t, rsp_login_t, order_t, action_t, order_status_t, trade_t, rsp_t> imp_t;

    // action_ids = false 时像 REM / XTP：撤单结构里取不到订单号和交易所编号。
    // hex_ids = true 时像 USTP：柜台单号是 16 进制串，local_id 要按 16 进制解析。
    class fake_td_t : public imp_t
    {
        public:
            explicit fake_td_t(api_state_t& state, bool action_ids = true, bool hex_ids = false, uint64_t first_ref = 1)
              : imp_t("tcp://fake", "broker", "user", "password", 0, new api_t(state), false), state_(state),
                action_ids_(action_ids), hex_ids_(hex_ids), next_ref_(first_ref)
            {
                run();
            }

            // 重连线程会调本类的 do_reconnect：先停掉它再析构
            ~fake_td_t()
            {
                shutdown();
            }

            // 模拟柜台的持仓查询应答：追加 rows 行，last 时按 error_id 收尾
            void position_response(int request_id, int rows, bool last, int error_id = 0)
            {
                auto position = pending_result<query_position_t>(request_id);
                if (!position)
                {
                    return;
                }

                for (int i = 0; i < rows; ++i)
                {
                    position->add_info()->set_contract("rb2610");
                }
                complete_query(request_id, last, error_id);
            }

            // 模拟柜台不带行的最后一包应答
            void last_response(int request_id, int error_id = 0)
            {
                complete_query(request_id, true, error_id);
            }

        private:
            std::string id_string(uint64_t ref) const
            {
                if (!hex_ids_)
                {
                    return std::to_string(ref);
                }
                std::ostringstream oss;
                oss << std::hex << ref;
                return oss.str();
            }

            uint64_t do_get_local_id(const std::string& td_order_id) override
            {
                return hex_ids_ ? std::strtoull(td_order_id.c_str(), nullptr, 16) : parse_order_ref_id(td_order_id);
            }

            void do_forget_order(uint64_t local_id) override
            {
                state_.forgotten.push_back(local_id);
            }

            int do_query_action_with_id(query_order_t&, api_t*, int id) override
            {
                state_.queries.push_back(id);
                return state_.query_rc;
            }

            bool needs_reconnect() const override
            {
                return state_.reconnect;
            }

            // 像 XTP：重连就是重新登录一次
            int do_reconnect(api_t*) override
            {
                ++state_.reconnects;
                return request_login();
            }

            std::chrono::milliseconds reconnect_delay(int) const override
            {
                return std::chrono::milliseconds(1);
            }

            std::string do_get_td_trade_id(const trade_t& trade) override { return id_string(trade.Ref); }
            std::string do_get_td_order_id(const order_status_t& order) override { return id_string(order.Ref); }
            std::string do_get_exch_order_id(const order_status_t& order) override { return order.SysID; }
            std::string do_get_td_place_id(const order_t& order) override { return id_string(order.Ref); }

            std::string do_get_td_order_id(const action_t& action) override
            {
                return action_ids_ ? id_string(action.Ref) : std::string();
            }

            std::string do_get_action_exch_id(const action_t& action) override
            {
                return action_ids_ ? std::string(action.SysID) : std::string();
            }

            std::string do_proto2td_order(const place_order_t&, order_t& to) override
            {
                to.Ref = next_ref_++;
                return id_string(to.Ref);
            }

            void do_proto2td_action(const rsp_login_t&, const cancel_order_t& from, action_t& to) override
            {
                to.Ref = from.local_id();
                ploutus::utils::copy_cstr(to.SysID, from.exchange_id());
            }

            bool do_td2proto_result(const trade_t& trade, order_result_t& result) override
            {
                result.set_volume(static_cast<int64_t>(trade.Volume));
                result.set_price(trade.Price);
                return true;
            }

            bool do_td2proto_result(const order_status_t& order, order_result_t& result) override
            {
                if (order.SysID[0])
                {
                    result.set_exchange_id(order.SysID);
                }
                result.set_status(static_cast<order_result_t::status_t>(order.Status));
                result.set_done(order.Done);
                return true;
            }

            // 与 CTP 一致：报单应答成功静默，失败推 REJECT
            bool do_td2proto_result(const order_t&, const rsp_t& resp, order_result_t&) override
            {
                return resp.ErrorID != 0;
            }

            api_state_t& state_;
            bool action_ids_;
            bool hex_ids_;
            uint64_t next_ref_;
    };

    struct order_sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            if (msg.type == msg_t::ORD_STS)
            {
                reports.push_back(*static_cast<const order_result_t*>(msg.buf));
            }
        }

        std::vector<order_result_t> reports;
    };

    struct position_sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            if (msg.type == msg_t::POS_STS)
            {
                results.push_back(*static_cast<const query_position_t*>(msg.buf));
            }
        }

        std::vector<query_position_t> results;
    };

    // 记下每条查询结果的消息类型，以及几种结果的内容
    struct query_sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            types.push_back(msg.type);
            switch (msg.type)
            {
                case msg_t::DEPTH_STS:
                    depth.push_back(*static_cast<const query_depth_result*>(msg.buf));
                    break;

                case msg_t::COMIS_STS:
                    commission.push_back(*static_cast<const query_commission_result*>(msg.buf));
                    break;

                case msg_t::CUSCAP_STS:
                    capital.push_back(*static_cast<const query_customercapital_t*>(msg.buf));
                    break;

                default:
                    break;
            }
        }

        std::vector<int> types;
        std::vector<query_depth_result> depth;
        std::vector<query_commission_result> commission;
        std::vector<query_customercapital_t> capital;
    };

    struct session_sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            if (msg.type == msg_t::TD_SESSION)
            {
                sessions.push_back(*static_cast<const td_session_t*>(msg.buf));
            }
        }

        std::vector<td_session_t> sessions;
    };

    // 重连线程上也会推状态：加锁收集
    struct locked_session_sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            if (msg.type == msg_t::TD_SESSION)
            {
                std::lock_guard<std::mutex> lock(mutex);
                states.push_back(static_cast<const td_session_t*>(msg.buf)->state());
            }
        }

        std::vector<td_session_t::state_t> snapshot()
        {
            std::lock_guard<std::mutex> lock(mutex);
            return states;
        }

        std::mutex mutex;
        std::vector<td_session_t::state_t> states;
    };

    // 等重连线程做到 done() 为真，最多 2 秒
    template <typename pred_t>
    bool wait_until(pred_t done)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!done())
        {
            if (std::chrono::steady_clock::now() > deadline)
            {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    void place(fake_td_t& td, const std::shared_ptr<receptor_i>& receptor, int64_t volume)
    {
        place_order_t order;
        order.set_timestamp(0);
        order.set_contract("rb2610");
        order.set_price(3500.0);
        order.set_volume(volume);
        msg_t msg = { msg_t::PLC_ORD, &order };
        td.send(msg, receptor);
    }

    void cancel(fake_td_t& td, const std::shared_ptr<receptor_i>& receptor, bool external, uint64_t local_id,
                const std::string& exchange_id = "")
    {
        cancel_order_t order;
        order.set_local_id(local_id);
        order.set_exchange_id(exchange_id);
        msg_t msg = { external ? msg_t::EXT_ABT : msg_t::ABT_ORD, &order };
        td.send(msg, receptor);
    }
}

TEST_CASE("ftdc td: order insert the API refuses becomes a REJECT and is no longer tracked", "[ftdc][td]")
{
    api_state_t api;
    api.insert_rc = -2;   // 例如 CTP 未处理请求超过许可数
    fake_td_t td(api);
    auto sink = std::make_shared<order_sink_t>();

    place(td, sink, 3);

    CHECK(api.inserts == 1);
    REQUIRE(sink->reports.size() == 2);
    CHECK(sink->reports[0].status() == order_result_t::NEW);
    const auto& reject = sink->reports[1];
    const uint64_t local_id = reject.local_id();
    CHECK(reject.status() == order_result_t::REJECT);
    CHECK(reject.done());
    CHECK(reject.remain_volume() == 0);
    CHECK(reject.cancel_volume() == 3);

    // 已移出在途表：再撤这笔单不会发到柜台
    cancel(td, sink, false, local_id);
    CHECK(api.actions == 0);
    CHECK(sink->reports.size() == 2);
}

TEST_CASE("ftdc td: order insert the API accepts stays working", "[ftdc][td]")
{
    api_state_t api;
    fake_td_t td(api);
    auto sink = std::make_shared<order_sink_t>();

    place(td, sink, 2);

    REQUIRE(sink->reports.size() == 1);
    CHECK(sink->reports[0].status() == order_result_t::NEW);
    CHECK_FALSE(sink->reports[0].done());

    cancel(td, sink, false, sink->reports[0].local_id());
    CHECK(api.actions == 1);
    CHECK(sink->reports.size() == 1);   // 撤单发出后等柜台回报
}

TEST_CASE("ftdc td: cancel the API refuses becomes CANCEL_REJECTED and the order stays working", "[ftdc][td]")
{
    bool action_ids = true;
    SECTION("adapter maps cancel ids, like CTP / USTP") { action_ids = true; }
    SECTION("adapter cannot map cancel ids, like REM / XTP") { action_ids = false; }
    api_state_t api;
    fake_td_t td(api, action_ids);
    auto sink = std::make_shared<order_sink_t>();
    place(td, sink, 2);
    REQUIRE(sink->reports.size() == 1);
    const uint64_t local_id = sink->reports[0].local_id();

    api.action_rc = -1;
    cancel(td, sink, false, local_id);

    CHECK(api.actions == 1);
    REQUIRE(sink->reports.size() == 2);
    CHECK(sink->reports[1].local_id() == local_id);
    CHECK(sink->reports[1].status() == order_result_t::CANCEL_REJECTED);
    CHECK_FALSE(sink->reports[1].done());

    // 仍在途：下一次撤单照常发出
    api.action_rc = 0;
    cancel(td, sink, false, local_id);
    CHECK(api.actions == 2);
}

TEST_CASE("ftdc td: external cancel the API refuses is reported back to its requester", "[ftdc][td]")
{
    bool action_ids = true;
    SECTION("adapter maps cancel ids, like CTP / USTP") { action_ids = true; }
    SECTION("adapter cannot map cancel ids, like REM / XTP") { action_ids = false; }
    api_state_t api;
    api.action_rc = -1;
    fake_td_t td(api, action_ids);
    auto requester = std::make_shared<order_sink_t>();

    cancel(td, requester, true, 0, "X9");

    CHECK(api.actions == 1);
    REQUIRE(requester->reports.size() == 1);
    CHECK(requester->reports[0].exchange_id() == "X9");
    CHECK(requester->reports[0].status() == order_result_t::CANCEL_REJECTED);
    CHECK_FALSE(requester->reports[0].done());
}

TEST_CASE("ftdc td: external cancel of a working order the API refuses goes to the order's receptor", "[ftdc][td]")
{
    bool action_ids = true;
    SECTION("adapter maps cancel ids, like CTP / USTP") { action_ids = true; }
    SECTION("adapter cannot map cancel ids, like REM / XTP") { action_ids = false; }
    api_state_t api;
    fake_td_t td(api, action_ids);
    auto owner = std::make_shared<order_sink_t>();
    place(td, owner, 1);
    REQUIRE(owner->reports.size() == 1);
    const uint64_t local_id = owner->reports[0].local_id();
    order_status_t accepted = { local_id, "S7", order_result_t::ACCEPT, false };
    td.OnRtnOrder(&accepted);
    REQUIRE(owner->reports.size() == 2);

    api.action_rc = -1;
    auto requester = std::make_shared<order_sink_t>();
    cancel(td, requester, true, 0, "S7");

    CHECK(requester->reports.empty());
    REQUIRE(owner->reports.size() == 3);
    CHECK(owner->reports[2].local_id() == local_id);
    CHECK(owner->reports[2].status() == order_result_t::CANCEL_REJECTED);
}

TEST_CASE("ftdc td: batch order is sent as single orders", "[ftdc][td]")
{
    api_state_t api;
    fake_td_t td(api);
    auto sink = std::make_shared<order_sink_t>();

    ploutus::protobuf::batch_place_order_t batch;
    batch.set_order_count(2);
    for (int64_t volume : { 1, -2 })
    {
        auto* order = batch.add_order_list();
        order->set_timestamp(0);
        order->set_contract("rb2610");
        order->set_price(3500.0);
        order->set_volume(volume);
    }
    msg_t msg = { msg_t::BAT_PLC_ORD, &batch };
    td.send(msg, sink);

    CHECK(api.inserts == 2);
    REQUIRE(sink->reports.size() == 2);
    CHECK(sink->reports[0].status() == order_result_t::NEW);
    CHECK(sink->reports[0].target_vo() == 1);
    CHECK(sink->reports[1].status() == order_result_t::NEW);
    CHECK(sink->reports[1].target_vo() == -2);
    CHECK(sink->reports[0].local_id() != sink->reports[1].local_id());
}

TEST_CASE("ftdc td: front disconnect publishes DISCONNECTED, reconnect logs in again", "[ftdc][td]")
{
    api_state_t api;
    fake_td_t td(api);
    auto sink = std::make_shared<session_sink_t>();

    td.set_session_receptor(sink);   // 立即推一次当前状态
    REQUIRE(sink->sessions.size() == 1);
    CHECK(sink->sessions[0].state() == td_session_t::LOGGED_IN);

    td.OnFrontDisconnected(4097);
    REQUIRE(sink->sessions.size() == 2);
    CHECK(sink->sessions[1].state() == td_session_t::DISCONNECTED);
    CHECK(sink->sessions[1].code() == 4097);

    td.OnFrontConnected();   // API 自动重连 → 模板重新登录
    REQUIRE(sink->sessions.size() == 4);
    CHECK(sink->sessions[2].state() == td_session_t::CONNECTED);
    CHECK(sink->sessions[3].state() == td_session_t::LOGGED_IN);

    // API 自己会重连的柜台，模板不插手
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(api.reconnects == 0);
}

TEST_CASE("ftdc td: a login request the API refuses is reported as LOGIN_FAILED", "[ftdc][td]")
{
    api_state_t api;
    fake_td_t td(api);
    auto sink = std::make_shared<session_sink_t>();
    td.set_session_receptor(sink);

    api.login_rc = -2;
    td.OnFrontConnected();
    REQUIRE(sink->sessions.size() == 3);
    CHECK(sink->sessions[1].state() == td_session_t::CONNECTED);
    CHECK(sink->sessions[2].state() == td_session_t::LOGIN_FAILED);
    CHECK(sink->sessions[2].code() == -2);
}

TEST_CASE("ftdc td: a counter whose API does not reconnect is logged in again by the template", "[ftdc][td][reconnect]")
{
    typedef std::vector<td_session_t::state_t> states_t;
    api_state_t api;
    api.reconnect = true;
    fake_td_t td(api);
    auto sink = std::make_shared<locked_session_sink_t>();
    td.set_session_receptor(sink);
    REQUIRE(sink->snapshot() == (states_t{ td_session_t::LOGGED_IN }));

    // 前两次重新登录被拒，第三次成功；登录成功后不再重连
    api.login_failures = 2;
    td.OnFrontDisconnected(4097);
    REQUIRE(wait_until([&] { return sink->snapshot().size() == 5; }));
    CHECK(sink->snapshot() == (states_t{ td_session_t::LOGGED_IN, td_session_t::DISCONNECTED,
        td_session_t::LOGIN_FAILED, td_session_t::LOGIN_FAILED, td_session_t::LOGGED_IN }));
    CHECK(api.reconnects == 3);

    // 再断一次，照样重连
    td.OnFrontDisconnected(4097);
    REQUIRE(wait_until([&] { return sink->snapshot().size() == 7; }));
    CHECK(sink->snapshot().back() == td_session_t::LOGGED_IN);
    CHECK(api.reconnects == 4);
}

TEST_CASE("ftdc td: shutdown stops the reconnect thread", "[ftdc][td][reconnect]")
{
    api_state_t api;
    api.reconnect = true;
    fake_td_t td(api);

    api.login_failures = 1000000;   // 一直登录不上
    td.OnFrontDisconnected(4097);
    REQUIRE(wait_until([&] { return api.reconnects >= 3; }));

    td.shutdown();
    const int attempts = api.reconnects;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(api.reconnects == attempts);
}

TEST_CASE("ftdc td: local ids come from the adapter's parser, paired with its order id format", "[ftdc][td]")
{
    // 0x1a、0x1b：按十进制解析都会得到 1，两笔单撞成同一个 local_id
    api_state_t api;
    fake_td_t td(api, true, true, 0x1a);
    auto receptor = std::make_shared<order_sink_t>();
    place(td, receptor, 1);
    place(td, receptor, 2);

    REQUIRE(receptor->reports.size() == 2);
    CHECK(receptor->reports[0].local_id() == 0x1a);
    CHECK(receptor->reports[1].local_id() == 0x1b);

    cancel(td, receptor, false, 0x1a);
    CHECK(api.actions == 1);
    CHECK(api.last_action_ref == 0x1a);
}

TEST_CASE("ftdc td: an order leaving tracking is reported to the adapter", "[ftdc][td]")
{
    api_state_t api;
    fake_td_t td(api);
    auto receptor = std::make_shared<order_sink_t>();

    place(td, receptor, 1);
    CHECK(api.forgotten.empty());
    order_status_t done = { 1, "S1", order_result_t::FILLED, true };
    td.OnRtnOrder(&done);
    CHECK((api.forgotten == std::vector<uint64_t>{ 1 }));

    api.insert_rc = -1;   // 同步发单失败转拒单，同样离开跟踪
    place(td, receptor, 1);
    CHECK((api.forgotten == std::vector<uint64_t>{ 1, 2 }));
}

TEST_CASE("ftdc td: query rows accumulate until the last packet and are delivered once", "[ftdc][td][query]")
{
    api_state_t api;
    fake_td_t td(api);
    auto receptor = std::make_shared<position_sink_t>();
    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);
    msg_t msg = { msg_t::QUE_ORD, &query };

    td.send(msg, receptor);
    REQUIRE(api.queries.size() == 1);
    const int first = api.queries[0];

    SECTION("success")
    {
        td.position_response(first, 2, false);
        CHECK(receptor->results.empty());
        td.position_response(first, 1, true);
        REQUIRE(receptor->results.size() == 1);
        CHECK(receptor->results[0].succeed());
        CHECK(receptor->results[0].info_size() == 3);

        // 已收尾：迟到的应答不再交付
        td.position_response(first, 1, true);
        CHECK(receptor->results.size() == 1);
    }

    SECTION("error on the last packet drops the rows")
    {
        td.position_response(first, 2, false);
        td.position_response(first, 0, true, 90);
        REQUIRE(receptor->results.size() == 1);
        CHECK_FALSE(receptor->results[0].succeed());
        CHECK(receptor->results[0].info_size() == 0);
    }

    SECTION("request the API refuses to send")
    {
        api.query_rc = -3;
        td.send(msg, receptor);
        REQUIRE(api.queries.size() == 2);
        REQUIRE(receptor->results.size() == 1);
        CHECK_FALSE(receptor->results[0].succeed());

        // 第一笔仍在等应答，互不影响
        td.position_response(first, 1, true);
        REQUIRE(receptor->results.size() == 2);
        CHECK(receptor->results[1].succeed());
    }
}

TEST_CASE("ftdc td: queries still waiting for an answer fail when the front disconnects", "[ftdc][td][query]")
{
    api_state_t api;
    fake_td_t td(api);
    auto receptor = std::make_shared<position_sink_t>();
    query_order_t query;
    query.set_contract("");
    query.set_kind(query_order_t::POSITION);
    msg_t msg = { msg_t::QUE_ORD, &query };

    td.send(msg, receptor);
    td.send(msg, receptor);
    REQUIRE(api.queries.size() == 2);
    td.position_response(api.queries[0], 2, false);   // 第一笔收了一半

    td.OnFrontDisconnected(4097);
    REQUIRE(receptor->results.size() == 2);
    CHECK_FALSE(receptor->results[0].succeed());
    CHECK(receptor->results[0].info_size() == 0);
    CHECK_FALSE(receptor->results[1].succeed());

    // 旧会话迟到的应答不再交付
    td.position_response(api.queries[0], 1, true);
    td.position_response(api.queries[1], 1, true);
    CHECK(receptor->results.size() == 2);

    // 重连登录后的新查询照常
    td.OnFrontConnected();
    td.send(msg, receptor);
    REQUIRE(api.queries.size() == 3);
    td.position_response(api.queries[2], 1, true);
    REQUIRE(receptor->results.size() == 3);
    CHECK(receptor->results[2].succeed());
    CHECK(receptor->results[2].info_size() == 1);
}

TEST_CASE("ftdc td: each query kind is delivered with its own message type", "[ftdc][td][query]")
{
    api_state_t api;
    fake_td_t td(api);
    auto sink = std::make_shared<query_sink_t>();
    auto ask = [&](query_order_t::type_t kind, const std::string& contract)
    {
        query_order_t query;
        query.set_contract(contract);
        query.set_kind(kind);
        msg_t msg = { msg_t::QUE_ORD, &query };
        td.send(msg, sink);
        return api.queries.back();
    };

    const int depth = ask(query_order_t::DEPTH, "rb2610");
    const int instr = ask(query_order_t::INSTR, "");
    const int commission = ask(query_order_t::COMMISS, "rb2610");
    const int capital = ask(query_order_t::CUSTOMERCAPITAL, "");
    REQUIRE(api.queries.size() == 4);

    td.last_response(depth);
    td.last_response(instr);
    td.last_response(commission, 90);   // 失败：交付空结果，succeed=false，合约名保留
    td.last_response(capital);

    CHECK((sink->types == std::vector<int>{ msg_t::DEPTH_STS, msg_t::INSTR_STS, msg_t::COMIS_STS, msg_t::CUSCAP_STS }));
    REQUIRE(sink->depth.size() == 1);
    CHECK(sink->depth[0].id() == std::to_string(depth));
    REQUIRE(sink->commission.size() == 1);
    CHECK_FALSE(sink->commission[0].succeed());
    CHECK(sink->commission[0].contract() == "rb2610");
    REQUIRE(sink->capital.size() == 1);
    CHECK(sink->capital[0].succeed());

    // 种类不符时取不到缓冲：按持仓结果去写合约查询，什么也写不进、不交付
    const int other = ask(query_order_t::INSTR, "");
    td.position_response(other, 1, true);
    CHECK(sink->types.size() == 4);
    td.last_response(other);
    REQUIRE(sink->types.size() == 5);
    CHECK(sink->types.back() == msg_t::INSTR_STS);
}
