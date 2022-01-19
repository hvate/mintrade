/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "tick_dumper_t.h"
#include "../fix/market_data/market_data_snapshot_full_refresh_t.h"
#include "../fix/market_data/market_data_request_t.h"
#include "../time/calendar_time_t.h"
#include "protobuf/market_data_t.pb.h"
#include <cassert>

using namespace ploutus::pricer;
using ploutus::fix::message_i;
using ploutus::fix::market_data::market_data_snapshot_full_refresh_t;
using ploutus::fix::market_data::market_data_request_t;
using ploutus::fix::types::msg_type_t;
using ploutus::fix::types::md_entry_type_t;
using ploutus::fix::types::string_t;
using ploutus::time::calendar_time_t;
using ploutus::i::sender_i;
using std::shared_ptr;
using ploutus::protobuf::market_data_t;

tick_dumper_t::tick_dumper_t(db_ptr_t db) : db_(db)
{
}

shared_ptr<tick_dumper_t> tick_dumper_t::new_tick_dumper(
    shared_ptr<sender_i> sender,
    db_ptr_t db,
    const std::string & instr)
{
    using ploutus::fix::market_data::market_data_request_t;
    using ploutus::fix::types::subscription_request_type_t;

    shared_ptr<market_data_request_t> md_req(new market_data_request_t);
    md_req->subscription_request_type() = subscription_request_type_t::SUBSCRIBE;
    md_req->instrmt_md_req_grp().no_related_sym() = 1;
    md_req->instrmt_md_req_grp().instrument(0).symbol().reset(
        new string_t(instr));
    md_req->md_req_grp().no_md_entry_types() = 5;
    md_req->md_req_grp().md_entry_type(0) = md_entry_type_t::SETTLEMENT_PRICE;
    md_req->md_req_grp().md_entry_type(1) = md_entry_type_t::TRADE_VOLUME;
    md_req->md_req_grp().md_entry_type(2) = md_entry_type_t::BID;
    md_req->md_req_grp().md_entry_type(3) = md_entry_type_t::OFFER;
    md_req->md_req_grp().md_entry_type(4) = md_entry_type_t::OPEN_INTEREST;
    auto dumper = shared_ptr<tick_dumper_t>(
        new tick_dumper_t(db));
    sender->send(md_req, dumper);
    return dumper;
}

tick_dumper_t::~tick_dumper_t(void)
{
}

void tick_dumper_t::recv(shared_ptr<message_i> rsp)
{
    assert(false);
}

void tick_dumper_t::fast_recv(const void * raw)
{
	const market_data_t & md = *((const market_data_t*)raw);
    auto date = calendar_time_t::from_nano_since_epoch(
            md.timestamps().exchange()).date_str();
    if (date != date_)
    {
        storage_ = db_->get_storage(date);
        date_ = date;
    }
    storage_->append(md);
}

