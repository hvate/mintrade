/*
 * FTDC 交易模板（td_exchange_imp_t）的通用约定，不依赖任何柜台 SDK：
 *   - 下单 / 撤单 API 同步返回非 0（请求没发出去）时转成 REJECT / CANCEL_REJECTED 回报；
 *   - 断线（OnFrontDisconnected）由模板推 TD_SESSION DISCONNECTED，重连后再推 CONNECTED / LOGGED_IN。
 */

#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <ploutus/utils/cstr_copy.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <catch.hpp>

using namespace ploutus::exchange::ftdc;
using ploutus::i::receptor_i;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::place_order_t;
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
        int inserts = 0;
        int actions = 0;
    };

    class api_t
    {
        public:
            explicit api_t(api_state_t& state) : state_(state) {}

            int ReqUserLogin(req_login_t*, int)
            {
                rsp_login_t rsp_login = {};
                rsp_t rsp = {};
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

            int ReqOrderAction(action_t*, int)
            {
                ++state_.actions;
                return state_.action_rc;
            }

        private:
            api_state_t& state_;
            spi_t* spi_ = nullptr;
    };

    typedef td_exchange_imp_t<api_t, spi_t, req_login_t, rsp_login_t, order_t, action_t, order_status_t, trade_t, rsp_t> imp_t;

    class fake_td_t : public imp_t
    {
        public:
            explicit fake_td_t(api_state_t& state)
              : imp_t("tcp://fake", "broker", "user", "password", 0, new api_t(state), false)
            {
                run();
            }

        private:
            std::string do_get_td_trade_id(const trade_t& trade) override { return std::to_string(trade.Ref); }
            std::string do_get_td_order_id(const order_status_t& order) override { return std::to_string(order.Ref); }
            std::string do_get_td_order_id(const action_t& action) override { return std::to_string(action.Ref); }
            std::string do_get_exch_order_id(const order_status_t& order) override { return order.SysID; }
            std::string do_get_td_place_id(const order_t& order) override { return std::to_string(order.Ref); }
            std::string do_get_action_exch_id(const action_t& action) override { return action.SysID; }

            std::string do_proto2td_order(const place_order_t&, order_t& to) override
            {
                to.Ref = next_ref_++;
                return std::to_string(to.Ref);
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
                result.set_status(static_cast<order_result_t::status_t>(order.Status));
                result.set_done(order.Done);
                return true;
            }

            // 与 CTP 一致：报单应答成功静默，失败推 REJECT
            bool do_td2proto_result(const order_t&, const rsp_t& resp, order_result_t&) override
            {
                return resp.ErrorID != 0;
            }

            uint64_t next_ref_ = 1;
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
    api_state_t api;
    fake_td_t td(api);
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
    api_state_t api;
    api.action_rc = -1;
    fake_td_t td(api);
    auto requester = std::make_shared<order_sink_t>();

    cancel(td, requester, true, 0, "X9");

    CHECK(api.actions == 1);
    REQUIRE(requester->reports.size() == 1);
    CHECK(requester->reports[0].exchange_id() == "X9");
    CHECK(requester->reports[0].status() == order_result_t::CANCEL_REJECTED);
    CHECK_FALSE(requester->reports[0].done());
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
}
