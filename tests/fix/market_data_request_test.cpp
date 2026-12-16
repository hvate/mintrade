/*
 * Unit tests for FIX market data request.
 */

#include <catch.hpp>

#include "fix/market_data/market_data_request_t.h"
#include "fix/market_data/market_data_snapshot_full_refresh_t.h"

using ploutus::fix::market_data::market_data_request_t;
using ploutus::fix::market_data::market_data_snapshot_full_refresh_t;
using ploutus::fix::types::md_entry_type_t;
using ploutus::fix::types::msg_type_t;
using ploutus::fix::types::string_t;
using ploutus::fix::types::subscription_request_type_t;

TEST_CASE("FIX market_data_request_t accessors", "[fix][market_data]")
{
    market_data_request_t req;
    REQUIRE(req.msg_type() == msg_type_t::MARKET_DATA_REQUEST);

    req.subscription_request_type() = subscription_request_type_t::SUBSCRIBE;
    req.instrmt_md_req_grp().no_related_sym() = 1;
    req.instrmt_md_req_grp().instrument(0).symbol().reset(new string_t("rb1705"));
    req.md_req_grp().no_md_entry_types() = 2;
    req.md_req_grp().md_entry_type(0) = md_entry_type_t::BID;
    req.md_req_grp().md_entry_type(1) = md_entry_type_t::OFFER;

    REQUIRE(req.subscription_request_type() == subscription_request_type_t::SUBSCRIBE);
    REQUIRE(req.instrmt_md_req_grp().no_related_sym() == 1);
    REQUIRE(req.instrmt_md_req_grp().instrument(0).symbol().has_value());
    REQUIRE(req.instrmt_md_req_grp().instrument(0).symbol()->value() == "rb1705");
    REQUIRE(req.md_req_grp().no_md_entry_types() == 2);
    REQUIRE(req.md_req_grp().md_entry_type(0) == md_entry_type_t::BID);
    REQUIRE(req.md_req_grp().md_entry_type(1) == md_entry_type_t::OFFER);
}

TEST_CASE("FIX market_data_snapshot_full_refresh_t accessors", "[fix][market_data]")
{
    market_data_snapshot_full_refresh_t snap;
    REQUIRE(snap.msg_type() == msg_type_t::MARKET_DATA_SNAPSHOT_FULL_REFRESH);

    snap.instrument().symbol().reset(new string_t("rb1705"));
    snap.md_full_grp().no_md_entries() = 1;
    snap.md_full_grp().md_entry_type(0) = md_entry_type_t::TRADE;

    REQUIRE(snap.instrument().symbol()->value() == "rb1705");
    REQUIRE(snap.md_full_grp().no_md_entries() == 1);
    REQUIRE(snap.md_full_grp().md_entry_type(0) == md_entry_type_t::TRADE);
}
