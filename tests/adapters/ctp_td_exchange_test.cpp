/*
 * CTP 交易适配器（ctp::td_exchange_t）：用假柜台 API 驱动真实适配器，不连前置。
 * 覆盖登录、报单字段、撤单标识、成交去重、跨会话回报、外部撤单、持仓 / 资金查询、
 * 在途单恢复查询和断线推送；流文件目录按账户分开。
 */

#include "ctp_stub_trader_api.h"
#include "../../src/adapters/ctp/td_exchange_t.h"   // rem 的同名头也在包含路径里，写全路径

#include <ploutus/interface/receptor_i.h>
#include <ploutus/protobuf/msg_t.h>
#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>

#include <boost/filesystem.hpp>

#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <catch.hpp>

using ploutus::i::receptor_i;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_customercapital_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::query_placeorder_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::td_session_t;

namespace
{
    template <size_t N>
    void set(char (&field)[N], const std::string& value)
    {
        std::memset(field, 0, N);
        std::strncpy(field, value.c_str(), N - 1);
    }

    // 假柜台记下的请求和登录应答参数；比适配器活得久（适配器 shutdown 时 Release 假 API）
    struct counter_t
    {
        CThostFtdcTraderSpi* spi = nullptr;
        int insert_rc = 0;
        int action_rc = 0;
        int query_rc = 0;
        int settlement_confirms = 0;
        bool released = false;
        std::vector<CThostFtdcInputOrderField> inserts;
        std::vector<CThostFtdcInputOrderActionField> actions;
        std::vector<std::pair<int, CThostFtdcQryOrderField>> order_queries;
        std::vector<std::pair<int, CThostFtdcQryTradeField>> trade_queries;
        std::vector<int> position_queries;
        std::vector<int> account_queries;
        std::vector<int> commission_queries;

        int front_id = 1;
        int session_id = 100;
        std::string trading_day = "20261211";
        std::string max_order_ref = "100";
    };

    class fake_api_t final : public ctp_test::stub_trader_api_t
    {
        public:
            explicit fake_api_t(counter_t& counter) : counter_(counter) {}

            void Release() override
            {
                counter_.released = true;
                delete this;
            }

            void RegisterSpi(CThostFtdcTraderSpi* spi) override { counter_.spi = spi; }
            void Init() override { counter_.spi->OnFrontConnected(); }

            int ReqUserLogin(CThostFtdcReqUserLoginField* request, int id) override
            {
                CThostFtdcRspUserLoginField rsp{};
                set(rsp.TradingDay, counter_.trading_day);
                set(rsp.BrokerID, request->BrokerID);
                set(rsp.UserID, request->UserID);
                set(rsp.MaxOrderRef, counter_.max_order_ref);
                rsp.FrontID = counter_.front_id;
                rsp.SessionID = counter_.session_id;
                CThostFtdcRspInfoField ok{};
                counter_.spi->OnRspUserLogin(&rsp, &ok, id, true);
                return 0;
            }

            int ReqSettlementInfoConfirm(CThostFtdcSettlementInfoConfirmField*, int) override
            {
                ++counter_.settlement_confirms;
                return 0;
            }

            int ReqOrderInsert(CThostFtdcInputOrderField* order, int) override
            {
                counter_.inserts.push_back(*order);
                return counter_.insert_rc;
            }

            int ReqOrderAction(CThostFtdcInputOrderActionField* action, int) override
            {
                counter_.actions.push_back(*action);
                return counter_.action_rc;
            }

            int ReqQryOrder(CThostFtdcQryOrderField* query, int id) override
            {
                counter_.order_queries.emplace_back(id, *query);
                return 0;
            }

            int ReqQryTrade(CThostFtdcQryTradeField* query, int id) override
            {
                counter_.trade_queries.emplace_back(id, *query);
                return 0;
            }

            int ReqQryInvestorPosition(CThostFtdcQryInvestorPositionField*, int id) override
            {
                counter_.position_queries.push_back(id);
                return counter_.query_rc;
            }

            int ReqQryInstrumentCommissionRate(CThostFtdcQryInstrumentCommissionRateField*, int id) override
            {
                counter_.commission_queries.push_back(id);
                return 0;
            }

            int ReqQryTradingAccount(CThostFtdcQryTradingAccountField*, int id) override
            {
                counter_.account_queries.push_back(id);
                return 0;
            }

        private:
            counter_t& counter_;
    };

    struct sink_t : receptor_i
    {
        void recv(const msg_t& msg) override
        {
            switch (msg.type)
            {
                case msg_t::ORD_STS:
                    orders.push_back(*static_cast<const order_result_t*>(msg.buf));
                    break;
                case msg_t::POS_STS:
                    positions.push_back(*static_cast<const query_position_t*>(msg.buf));
                    break;
                case msg_t::CUSCAP_STS:
                    capitals.push_back(*static_cast<const query_customercapital_t*>(msg.buf));
                    break;
                case msg_t::COMIS_STS:
                    commissions.push_back(*static_cast<const query_commission_result*>(msg.buf));
                    break;
                case msg_t::PLCORD_STS:
                    open_orders.push_back(*static_cast<const query_placeorder_t*>(msg.buf));
                    break;
                case msg_t::TD_SESSION:
                    sessions.push_back(*static_cast<const td_session_t*>(msg.buf));
                    break;
                default:
                    break;
            }
        }

        std::vector<order_result_t> orders;
        std::vector<query_position_t> positions;
        std::vector<query_customercapital_t> capitals;
        std::vector<query_commission_result> commissions;
        std::vector<query_placeorder_t> open_orders;
        std::vector<td_session_t> sessions;
    };

    struct fixture_t
    {
        fixture_t() : td(std::make_shared<ctp::td_exchange_t>("tcp://fake", "9999", "u1", "p1", new fake_api_t(counter))) {}

        ~fixture_t()
        {
            td->shutdown();
        }

        void place(int64_t volume, double price = 3500.0,
                   place_order_t::time_condition_t condition = place_order_t::GFD)
        {
            place_order_t order;
            order.set_timestamp(0);
            order.set_contract("rb2610");
            order.set_price(price);
            order.set_volume(volume);
            order.set_time_condition(condition);
            // 按 Ts 的做法先预取 OrderRef 再发：CTP 适配器只发带预取号的单
            uint64_t td_ref = 0;
            std::string session;
            REQUIRE(td->reserve_order_ref(td_ref, session));
            order.set_td_ref(td_ref);
            msg_t msg = { msg_t::PLC_ORD, &order };
            td->send(msg, owner);
        }

        // 不带预取号直接发：适配器应在本地拒掉，不发到柜台
        void place_without_ref(int64_t volume)
        {
            place_order_t order;
            order.set_timestamp(0);
            order.set_contract("rb2610");
            order.set_price(3500.0);
            order.set_volume(volume);
            order.set_time_condition(place_order_t::GFD);
            msg_t msg = { msg_t::PLC_ORD, &order };
            td->send(msg, owner);
        }

        void cancel(uint64_t local_id)
        {
            cancel_order_t order;
            order.set_local_id(local_id);
            msg_t msg = { msg_t::ABT_ORD, &order };
            td->send(msg, owner);
        }

        void external_cancel(const std::shared_ptr<receptor_i>& requester, const std::string& exchange_id, uint64_t local_id = 0)
        {
            cancel_order_t order;
            order.set_local_id(local_id);
            order.set_exchange_id(exchange_id);
            msg_t msg = { msg_t::EXT_ABT, &order };
            td->send(msg, requester);
        }

        void query(query_order_t::type_t kind, const std::shared_ptr<receptor_i>& receptor, const std::string& contract = "")
        {
            query_order_t order;
            order.set_kind(kind);
            order.set_contract(contract);
            msg_t msg = { msg_t::QUE_ORD, &order };
            td->send(msg, receptor);
        }

        // 本会话发出的委托的回报
        CThostFtdcOrderField order_report(const std::string& order_ref, const std::string& sys_id, char submit_status, char status,
                                          int total, int traded, int remaining) const
        {
            CThostFtdcOrderField order{};
            set(order.OrderRef, order_ref);
            set(order.OrderSysID, sys_id);
            set(order.ExchangeID, "SHFE");
            set(order.InstrumentID, "rb2610");
            set(order.TradingDay, counter.trading_day);
            order.FrontID = counter.front_id;
            order.SessionID = counter.session_id;
            order.Direction = THOST_FTDC_D_Buy;
            order.LimitPrice = 3500.0;
            order.OrderSubmitStatus = submit_status;
            order.OrderStatus = status;
            order.VolumeTotalOriginal = total;
            order.VolumeTraded = traded;
            order.VolumeTotal = remaining;
            return order;
        }

        CThostFtdcTradeField trade_report(const std::string& order_ref, const std::string& sys_id, const std::string& trade_id,
                                          int volume, double price) const
        {
            CThostFtdcTradeField trade{};
            set(trade.OrderRef, order_ref);
            set(trade.OrderSysID, sys_id);
            set(trade.ExchangeID, "SHFE");
            set(trade.InstrumentID, "rb2610");
            set(trade.TradingDay, counter.trading_day);
            set(trade.TradeID, trade_id);
            trade.Direction = THOST_FTDC_D_Buy;
            trade.Volume = volume;
            trade.Price = price;
            return trade;
        }

        // 其他会话的在途委托回报
        void foreign_working(const std::string& order_ref, const std::string& sys_id, const std::string& exchange)
        {
            auto foreign = order_report(order_ref, sys_id, THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_NoTradeQueueing, 1, 0, 1);
            set(foreign.ExchangeID, exchange);
            foreign.FrontID = 9;
            foreign.SessionID = 900;
            counter.spi->OnRtnOrder(&foreign);
        }

        // 下一笔买单并让柜台确认，返回 OrderRef
        std::string place_accepted(int volume, const std::string& sys_id)
        {
            place(volume);
            const std::string ref = counter.inserts.back().OrderRef;
            auto accepted = order_report(ref, sys_id, THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_NoTradeQueueing, volume, 0, volume);
            counter.spi->OnRtnOrder(&accepted);
            return ref;
        }

        counter_t counter;
        std::shared_ptr<ctp::td_exchange_t> td;
        std::shared_ptr<sink_t> owner = std::make_shared<sink_t>();
    };
}

TEST_CASE("ctp td: login confirms settlement and order refs continue after MaxOrderRef", "[ctp][td]")
{
    fixture_t f;
    CHECK(f.counter.settlement_confirms == 1);

    f.place(2, 3500.0, place_order_t::IOC);

    REQUIRE(f.counter.inserts.size() == 1);
    const auto& insert = f.counter.inserts[0];
    CHECK(std::string(insert.OrderRef) == "         101");   // 右对齐 12 位
    CHECK(std::string(insert.InstrumentID) == "rb2610");
    CHECK(std::string(insert.BrokerID) == "9999");
    CHECK(std::string(insert.InvestorID) == "u1");
    CHECK(insert.Direction == THOST_FTDC_D_Buy);
    CHECK(insert.CombOffsetFlag[0] == THOST_FTDC_OF_Open);
    CHECK(insert.TimeCondition == THOST_FTDC_TC_IOC);
    CHECK(insert.VolumeTotalOriginal == 2);
    CHECK(insert.LimitPrice == Approx(3500.0));

    REQUIRE(f.owner->orders.size() == 1);
    CHECK(f.owner->orders[0].status() == order_result_t::NEW);
    CHECK(f.owner->orders[0].local_id() == 101);
    CHECK(f.owner->orders[0].broker_session() == "20261211/1/100");
}

// Ts 发单前预取 OrderRef，把它和下单写进同一行流水再发
TEST_CASE("ctp td: a reserved order ref is sent as the OrderRef, out-of-order or stale ones are rejected locally", "[ctp][td]")
{
    fixture_t f;
    auto send = [&f](uint64_t td_ref)
    {
        place_order_t order;
        order.set_timestamp(0);
        order.set_contract("rb2610");
        order.set_price(3500.0);
        order.set_volume(1);
        order.set_time_condition(place_order_t::GFD);
        order.set_td_ref(td_ref);
        msg_t msg = { msg_t::PLC_ORD, &order };
        f.td->send(msg, f.owner);
    };

    uint64_t td_id = 0;
    std::string session;
    REQUIRE(f.td->reserve_order_ref(td_id, session));
    CHECK(td_id == 101);
    CHECK(session == "20261211/1/100");
    send(td_id);
    REQUIRE(f.counter.inserts.size() == 1);
    CHECK(std::string(f.counter.inserts[0].OrderRef) == "         101");
    REQUIRE(f.owner->orders.size() == 1);
    CHECK(f.owner->orders[0].local_id() == 101);
    CHECK(f.owner->orders[0].broker_session() == session);

    // 下一张单预取到的号接着往后
    f.place(1);
    CHECK(std::string(f.counter.inserts.back().OrderRef) == "         102");

    SECTION("a ref smaller than one already sent is not sent")
    {
        uint64_t first = 0;
        uint64_t second = 0;
        REQUIRE(f.td->reserve_order_ref(first, session));
        REQUIRE(f.td->reserve_order_ref(second, session));
        send(second);
        send(first);
        REQUIRE(f.counter.inserts.size() == 3);
        CHECK(std::string(f.counter.inserts.back().OrderRef) == "         104");
        const auto& rejected = f.owner->orders.back();
        CHECK(rejected.status() == order_result_t::REJECT);
        CHECK(rejected.done());
    }

    SECTION("a ref reserved before logging in again belongs to the old session")
    {
        uint64_t stale = 0;
        REQUIRE(f.td->reserve_order_ref(stale, session));
        CHECK(stale == 103);

        f.counter.session_id = 101;
        f.counter.spi->OnFrontDisconnected(0x1001);
        f.counter.spi->OnFrontConnected();

        uint64_t fresh = 0;
        REQUIRE(f.td->reserve_order_ref(fresh, session));
        CHECK(fresh == 104);
        CHECK(session == "20261211/1/101");

        send(stale);
        CHECK(f.counter.inserts.size() == 2);
        CHECK(f.owner->orders.back().status() == order_result_t::REJECT);
        send(fresh);
        REQUIRE(f.counter.inserts.size() == 3);
        CHECK(std::string(f.counter.inserts.back().OrderRef) == "         104");
    }
}

// 适配器只发 Ts 预取过 OrderRef 的单；没带号的单在本地拒掉，不发到柜台，也不占号
TEST_CASE("ctp td: an order without a reserved order ref is rejected locally and not sent", "[ctp][td]")
{
    fixture_t f;

    f.place_without_ref(1);
    CHECK(f.counter.inserts.empty());
    REQUIRE(f.owner->orders.size() == 1);
    CHECK(f.owner->orders[0].status() == order_result_t::REJECT);
    CHECK(f.owner->orders[0].done());
    CHECK(f.owner->orders[0].remain_volume() == 0);

    // 之后带预取号的单照常发出，号从 101 开始
    f.place(1);
    REQUIRE(f.counter.inserts.size() == 1);
    CHECK(std::string(f.counter.inserts[0].OrderRef) == "         101");
}

TEST_CASE("ctp td: accepted order is cancelled with its exchange code and OrderSysID", "[ctp][td]")
{
    fixture_t f;
    const std::string ref = f.place_accepted(2, "      123456");

    REQUIRE(f.owner->orders.size() == 2);
    const auto& accepted = f.owner->orders[1];
    CHECK(accepted.status() == order_result_t::ACCEPT);
    CHECK(accepted.exchange_id() == "      123456");
    CHECK(accepted.cancel_ready());

    f.cancel(accepted.local_id());

    REQUIRE(f.counter.actions.size() == 1);
    const auto& action = f.counter.actions[0];
    CHECK(std::string(action.OrderRef) == ref);
    CHECK(std::string(action.ExchangeID) == "SHFE");
    CHECK(std::string(action.OrderSysID) == "      123456");
    CHECK(action.ActionFlag == THOST_FTDC_AF_Delete);
}

TEST_CASE("ctp td: fills accumulate, duplicate trade ids are dropped, average price is kept", "[ctp][td]")
{
    fixture_t f;
    const std::string ref = f.place_accepted(2, "      123456");

    auto first = f.trade_report(ref, "      123456", "T1", 1, 3500.0);
    f.counter.spi->OnRtnTrade(&first);
    f.counter.spi->OnRtnTrade(&first);
    auto second = f.trade_report(ref, "      123456", "T2", 1, 3510.0);
    f.counter.spi->OnRtnTrade(&second);

    REQUIRE(f.owner->orders.size() == 4);   // NEW、ACCEPT、两笔成交
    CHECK(f.owner->orders[2].status() == order_result_t::PARTIAL);
    CHECK(f.owner->orders[2].filled_volume() == 1);
    const auto& filled = f.owner->orders[3];
    CHECK(filled.status() == order_result_t::FILLED);
    CHECK(filled.done());
    CHECK(filled.filled_volume() == 2);
    CHECK(filled.avg_filled_px() == Approx(3505.0));

    // 终态后已不在途：撤单不再发给柜台
    f.cancel(filled.local_id());
    CHECK(f.counter.actions.empty());
}

TEST_CASE("ctp td: cancelled remainder ends the order", "[ctp][td]")
{
    fixture_t f;
    const std::string ref = f.place_accepted(3, "      123456");
    auto fill = f.trade_report(ref, "      123456", "T1", 1, 3500.0);
    f.counter.spi->OnRtnTrade(&fill);

    auto cancelled = f.order_report(ref, "      123456", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_Canceled, 3, 1, 0);
    f.counter.spi->OnRtnOrder(&cancelled);

    REQUIRE(f.owner->orders.size() == 4);
    const auto& last = f.owner->orders[3];
    CHECK(last.done());
    CHECK(last.status() == order_result_t::PARTIAL);
    CHECK(last.filled_volume() == 1);
    CHECK(last.cancel_volume() == 2);
    CHECK(last.remain_volume() == 0);
}

TEST_CASE("ctp td: same OrderRef from another session goes to the external listener", "[ctp][td]")
{
    fixture_t f;
    auto listener = std::make_shared<sink_t>();
    f.td->set_external_order_receptor(listener);
    f.place(1);
    const std::string ref = f.counter.inserts.back().OrderRef;

    auto foreign = f.order_report(ref, "      777777", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_NoTradeQueueing, 1, 0, 1);
    foreign.FrontID = 9;
    foreign.SessionID = 900;
    f.counter.spi->OnRtnOrder(&foreign);

    CHECK(f.owner->orders.size() == 1);   // 只有 NEW
    REQUIRE(listener->orders.size() == 1);
    CHECK(listener->orders[0].exchange_id() == "      777777");
    CHECK(listener->orders[0].broker_session() == "20261211/9/900");
    CHECK_FALSE(listener->orders[0].done());
}

TEST_CASE("ctp td: external cancel of another session's order uses the exchange code it reported", "[ctp][td]")
{
    fixture_t f;
    auto listener = std::make_shared<sink_t>();
    f.td->set_external_order_receptor(listener);
    auto foreign = f.order_report("           5", "      777777", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_NoTradeQueueing, 1, 0, 1);
    set(foreign.ExchangeID, "DCE");
    foreign.FrontID = 9;
    foreign.SessionID = 900;
    f.counter.spi->OnRtnOrder(&foreign);
    REQUIRE(listener->orders.size() == 1);

    auto requester = std::make_shared<sink_t>();
    f.external_cancel(requester, "      777777");

    REQUIRE(f.counter.actions.size() == 1);
    const auto& action = f.counter.actions[0];
    CHECK(std::string(action.ExchangeID) == "DCE");
    CHECK(std::string(action.OrderSysID) == "      777777");
    CHECK(std::string(action.OrderRef).empty());
    CHECK(action.ActionFlag == THOST_FTDC_AF_Delete);
}

TEST_CASE("ctp td: external cancel names the foreign order even when the local id matches one of ours", "[ctp][td]")
{
    fixture_t f;
    auto listener = std::make_shared<sink_t>();
    f.td->set_external_order_receptor(listener);
    const std::string ref = f.place_accepted(1, "      123456");
    f.foreign_working(ref, "      777777", "DCE");
    REQUIRE(listener->orders.size() == 1);

    auto requester = std::make_shared<sink_t>();
    f.external_cancel(requester, "      777777", f.owner->orders[0].local_id());

    REQUIRE(f.counter.actions.size() == 1);
    const auto& action = f.counter.actions[0];
    CHECK(std::string(action.ExchangeID) == "DCE");
    CHECK(std::string(action.OrderSysID) == "      777777");
    CHECK(std::string(action.OrderRef).empty());
}

TEST_CASE("ctp td: a foreign order that has ended is no longer cancellable by exchange id", "[ctp][td]")
{
    fixture_t f;
    auto listener = std::make_shared<sink_t>();
    f.td->set_external_order_receptor(listener);
    f.foreign_working("           5", "      777777", "DCE");
    auto cancelled = f.order_report("           5", "      777777", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_Canceled, 1, 0, 0);
    set(cancelled.ExchangeID, "DCE");
    cancelled.FrontID = 9;
    cancelled.SessionID = 900;
    f.counter.spi->OnRtnOrder(&cancelled);
    REQUIRE(listener->orders.size() == 2);
    CHECK(listener->orders[1].done());

    auto requester = std::make_shared<sink_t>();
    f.external_cancel(requester, "      777777");

    // 交易所代码已清掉：撤单请求只带 OrderSysID，由柜台拒绝
    REQUIRE(f.counter.actions.size() == 1);
    CHECK(std::string(f.counter.actions[0].ExchangeID).empty());
    CHECK(f.counter.actions[0].ActionFlag == 0);
}

TEST_CASE("ctp td: open-order query rows of other sessions become cancellable by exchange id", "[ctp][td][query]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    f.query(query_order_t::PLACEORDER, receptor);
    REQUIRE(f.counter.order_queries.size() == 1);

    auto working = f.order_report("          42", "      888888", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_NoTradeQueueing, 3, 1, 2);
    set(working.ExchangeID, "CZCE");
    working.FrontID = 7;
    working.SessionID = 70;
    auto finished = f.order_report("          43", "      888889", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_AllTraded, 1, 1, 0);
    CThostFtdcRspInfoField ok{};
    const int id = f.counter.order_queries[0].first;
    f.counter.spi->OnRspQryOrder(&working, &ok, id, false);
    f.counter.spi->OnRspQryOrder(&finished, &ok, id, true);

    REQUIRE(receptor->open_orders.size() == 1);
    const auto& result = receptor->open_orders[0];
    CHECK(result.succeed());
    REQUIRE(result.info_size() == 2);
    CHECK(result.info(0).local_id() == 42);
    CHECK(result.info(0).broker_session() == "20261211/7/70");
    CHECK_FALSE(result.info(0).done());
    CHECK(result.info(0).remain_volume() == 2);
    CHECK(result.info(1).done());

    auto requester = std::make_shared<sink_t>();
    f.external_cancel(requester, "      888888");
    REQUIRE(f.counter.actions.size() == 1);
    CHECK(std::string(f.counter.actions[0].ExchangeID) == "CZCE");
    CHECK(f.counter.actions[0].ActionFlag == THOST_FTDC_AF_Delete);
}

TEST_CASE("ctp td: commission query succeeds with a rate row and fails on an empty answer", "[ctp][td][query]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    CThostFtdcRspInfoField ok{};

    f.query(query_order_t::COMMISS, receptor, "rb2610");
    REQUIRE(f.counter.commission_queries.size() == 1);
    CThostFtdcInstrumentCommissionRateField rate{};
    set(rate.InstrumentID, "rb");
    rate.OpenRatioByMoney = 0.0001;
    rate.CloseTodayRatioByVolume = 3.0;
    f.counter.spi->OnRspQryInstrumentCommissionRate(&rate, &ok, f.counter.commission_queries[0], true);

    f.query(query_order_t::COMMISS, receptor, "zz9999");
    REQUIRE(f.counter.commission_queries.size() == 2);
    f.counter.spi->OnRspQryInstrumentCommissionRate(nullptr, &ok, f.counter.commission_queries[1], true);

    REQUIRE(receptor->commissions.size() == 2);
    CHECK(receptor->commissions[0].succeed());
    CHECK(receptor->commissions[0].contract() == "rb2610");
    CHECK(receptor->commissions[0].openratiobymoney() == Approx(0.0001));
    CHECK(receptor->commissions[0].closetodayratiobyvolume() == Approx(3.0));
    CHECK_FALSE(receptor->commissions[1].succeed());
    CHECK(receptor->commissions[1].contract() == "zz9999");
}

TEST_CASE("ctp td: a query the API refuses to send is answered as failed", "[ctp][td][query]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    f.counter.query_rc = -3;
    f.query(query_order_t::POSITION, receptor);

    REQUIRE(f.counter.position_queries.size() == 1);
    REQUIRE(receptor->positions.size() == 1);
    CHECK_FALSE(receptor->positions[0].succeed());

    // 迟到的应答不再交付
    CThostFtdcRspInfoField ok{};
    f.counter.spi->OnRspQryInvestorPosition(nullptr, &ok, f.counter.position_queries[0], true);
    CHECK(receptor->positions.size() == 1);
}

TEST_CASE("ctp td: position query returns signed rows and skips empty ones", "[ctp][td][query]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    f.query(query_order_t::POSITION, receptor);
    REQUIRE(f.counter.position_queries.size() == 1);
    const int id = f.counter.position_queries[0];

    CThostFtdcInvestorPositionField long_row{};
    set(long_row.InstrumentID, "rb2610");
    long_row.PosiDirection = THOST_FTDC_PD_Long;
    long_row.Position = 3;
    long_row.TodayPosition = 1;
    long_row.YdPosition = 2;
    long_row.MarginRateByMoney = 0.1;
    CThostFtdcInvestorPositionField short_row = long_row;
    set(short_row.InstrumentID, "hc2610");
    short_row.PosiDirection = THOST_FTDC_PD_Short;
    CThostFtdcInvestorPositionField empty_row{};
    set(empty_row.InstrumentID, "i2609");
    empty_row.PosiDirection = THOST_FTDC_PD_Long;
    CThostFtdcRspInfoField ok{};

    f.counter.spi->OnRspQryInvestorPosition(&long_row, &ok, id, false);
    f.counter.spi->OnRspQryInvestorPosition(&empty_row, &ok, id, false);
    f.counter.spi->OnRspQryInvestorPosition(&short_row, &ok, id, true);

    REQUIRE(receptor->positions.size() == 1);
    const auto& result = receptor->positions[0];
    CHECK(result.succeed());
    REQUIRE(result.info_size() == 2);
    CHECK(result.info(0).contract() == "rb2610");
    CHECK(result.info(0).position() == 3);
    CHECK(result.info(0).ydposition() == 2);
    CHECK(result.info(0).marginratebymoney() == Approx(0.1));
    CHECK(result.info(1).contract() == "hc2610");
    CHECK(result.info(1).position() == -3);
}

TEST_CASE("ctp td: failed position query is reported as not succeeded", "[ctp][td][query]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    f.query(query_order_t::POSITION, receptor);
    REQUIRE(f.counter.position_queries.size() == 1);

    CThostFtdcRspInfoField error{};
    error.ErrorID = 90;
    f.counter.spi->OnRspQryInvestorPosition(nullptr, &error, f.counter.position_queries[0], true);

    REQUIRE(receptor->positions.size() == 1);
    CHECK_FALSE(receptor->positions[0].succeed());
}

TEST_CASE("ctp td: capital query returns the trading account", "[ctp][td][query]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    f.query(query_order_t::CUSTOMERCAPITAL, receptor);
    REQUIRE(f.counter.account_queries.size() == 1);

    CThostFtdcTradingAccountField account{};
    account.Available = 1000000.0;
    account.CurrMargin = 20000.0;
    account.Commission = 12.5;
    CThostFtdcRspInfoField ok{};
    f.counter.spi->OnRspQryTradingAccount(&account, &ok, f.counter.account_queries[0], true);

    REQUIRE(receptor->capitals.size() == 1);
    const auto& capital = receptor->capitals[0];
    CHECK(capital.succeed());
    REQUIRE(capital.info_size() == 1);
    CHECK(capital.info(0).availablecapital() == Approx(1000000.0));
    CHECK(capital.info(0).currmargin() == Approx(20000.0));
    CHECK(capital.info(0).commission() == Approx(12.5));
}

TEST_CASE("ctp td: recovery query replays an unfilled order of the original session", "[ctp][td][recovery]")
{
    fixture_t f;
    f.place(2);
    const auto& placed = f.owner->orders[0];
    const std::string ref = f.counter.inserts.back().OrderRef;

    f.td->reconcile_order(placed.local_id(), placed.broker_session(), "rb2610", f.owner);
    f.td->reconcile_order(placed.local_id(), placed.broker_session(), "rb2610", f.owner);   // 20 秒内同一接收方不重发
    REQUIRE(f.counter.order_queries.size() == 1);
    const int id = f.counter.order_queries[0].first;
    CHECK(std::string(f.counter.order_queries[0].second.InstrumentID) == "rb2610");

    auto cancelled = f.order_report(ref, "      123456", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_Canceled, 2, 0, 0);
    CThostFtdcRspInfoField ok{};
    f.counter.spi->OnRspQryOrder(&cancelled, &ok, id, true);

    REQUIRE(f.owner->orders.size() == 2);
    CHECK(f.owner->orders[1].status() == order_result_t::CANCEL);
    CHECK(f.owner->orders[1].done());
    CHECK(f.owner->orders[1].cancel_volume() == 2);
}

TEST_CASE("ctp td: recovery of a filled order queries its trades and replays them", "[ctp][td][recovery]")
{
    fixture_t f;
    f.place(2);
    const auto placed = f.owner->orders[0];
    const std::string ref = f.counter.inserts.back().OrderRef;

    f.td->reconcile_order(placed.local_id(), placed.broker_session(), "rb2610", f.owner);
    REQUIRE(f.counter.order_queries.size() == 1);
    auto traded = f.order_report(ref, "      123456", THOST_FTDC_OSS_Accepted, THOST_FTDC_OST_AllTraded, 2, 2, 0);
    CThostFtdcRspInfoField ok{};
    f.counter.spi->OnRspQryOrder(&traded, &ok, f.counter.order_queries[0].first, true);
    CHECK(f.owner->orders.size() == 1);   // 有成交：先不回放，等成交查询
    CHECK(f.counter.trade_queries.empty());

    // 成交查询在下一轮对账时发出
    f.td->reconcile_order(placed.local_id(), placed.broker_session(), "rb2610", f.owner);
    REQUIRE(f.counter.trade_queries.size() == 1);
    const int id = f.counter.trade_queries[0].first;
    CHECK(std::string(f.counter.trade_queries[0].second.ExchangeID) == "SHFE");

    auto trade = f.trade_report(ref, "      123456", "T1", 2, 3501.0);
    f.counter.spi->OnRspQryTrade(&trade, &ok, id, true);

    REQUIRE(f.owner->orders.size() == 2);
    CHECK(f.owner->orders[1].status() == order_result_t::FILLED);
    CHECK(f.owner->orders[1].filled_volume() == 2);
    CHECK(f.owner->orders[1].avg_filled_px() == Approx(3501.0));
}

TEST_CASE("ctp td: login carries the CTP trading day, front disconnect is published as DISCONNECTED", "[ctp][td][td_session]")
{
    fixture_t f;
    auto receptor = std::make_shared<sink_t>();
    f.td->set_session_receptor(receptor);
    REQUIRE(receptor->sessions.size() == 1);
    CHECK(receptor->sessions[0].state() == td_session_t::LOGGED_IN);
    CHECK(receptor->sessions[0].trading_day() == f.counter.trading_day);

    f.counter.spi->OnFrontDisconnected(0x1001);

    REQUIRE(receptor->sessions.size() == 2);
    CHECK(receptor->sessions[1].state() == td_session_t::DISCONNECTED);
    CHECK(receptor->sessions[1].code() == 0x1001);
    CHECK(receptor->sessions[1].trading_day() == f.counter.trading_day);   // 断线不清，仍是最近一次登录的
}

TEST_CASE("ctp td: shutdown releases the counter API", "[ctp][td]")
{
    auto f = std::make_unique<fixture_t>();
    f->td->shutdown();
    CHECK(f->counter.released);
}

TEST_CASE("ctp td: each account gets its own flow dir unless one is given", "[ctp][td]")
{
    CHECK(ctp::td_flow_path("9999", "u1", "") == "ctp_flow/td_9999_u1/");
    CHECK(ctp::td_flow_path("9999", "u2", "") != ctp::td_flow_path("9999", "u1", ""));
    CHECK(ctp::td_flow_path("rh_9999", "u1", "") == "ctp_flow/td_rh_9999_u1/");
    // 账户字段里的路径字符换掉，目录不会跑到别处
    CHECK(ctp::td_flow_path("../x", "a/b c", "") == "ctp_flow/td_.._x_a_b_c/");
    CHECK(ctp::td_flow_path("9999", "u1", "flow/acct1") == "flow/acct1/");
    CHECK(ctp::td_flow_path("9999", "u1", "flow/acct1/") == "flow/acct1/");
}

TEST_CASE("ctp td: the flow dir is created, and a file in its place throws", "[ctp][td]")
{
    namespace fs = boost::filesystem;
    const auto root = fs::temp_directory_path() / fs::unique_path("ctp_flow_test-%%%%-%%%%");
    const auto dir = (root / "a" / "b").string();

    const auto path = ctp::make_td_flow_dir("9999", "u1", dir);
    CHECK(path == dir + "/");
    CHECK(fs::is_directory(dir));
    CHECK(ctp::make_td_flow_dir("9999", "u1", dir) == path);   // 已有的目录直接用

    const auto file = (root / "file").string();
    std::ofstream(file) << "x";
    CHECK_THROWS_AS(ctp::make_td_flow_dir("9999", "u1", file), const std::runtime_error&);

    boost::system::error_code ec;
    fs::remove_all(root, ec);
}
