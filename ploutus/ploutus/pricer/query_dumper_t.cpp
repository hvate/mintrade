/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "query_dumper_t.h"
#include "../time/calendar_time_t.h"
#include "../log/logger_t.h"
#include "protobuf/query_t.pb.h"
#include <cassert>

using namespace ploutus::pricer;
using ploutus::time::calendar_time_t;
using ploutus::log::logger_t;
using ploutus::i::sender_i;
using std::shared_ptr;
using std::string;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::query_position_t;


query_dumper_t::query_dumper_t(std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string &filename) : db_(db)
{
    assert(sender);
    dumper_ = sender;
    storage_ = db_->get_storage(filename);
}

shared_ptr<query_dumper_t> query_dumper_t::new_query_dumper(
    shared_ptr<sender_i> sender,
    db_ptr_t db,
    const std::string & filename)
{
    auto dumper = shared_ptr<query_dumper_t>(
        new query_dumper_t(sender, db, filename));
    return dumper;
}

void query_dumper_t::query_action(const int &kind, const std::string &instr)
{
    query_order_t query;
    query.set_contract(instr);
    query.set_kind(query_order_t::type_t(kind));
    msg_t msg = { msg_t::QUE_ORD, &query};
    dumper_->send(msg, shared_from_this());
}

query_dumper_t::~query_dumper_t(void)
{
}

void query_dumper_t::recv(const protobuf::msg_t & msg)
{
    if(msg.type == msg_t::DEPTH_STS)
    {
        const query_depth_result & qd = *((const query_depth_result*)msg.buf);
        storage_->append(qd);
    }
    else if(msg.type == msg_t::INSTR_STS)
    {
        const query_instrument_result & qd = *((const query_instrument_result*)msg.buf);
        storage_->append(qd);
    }
    else if(msg.type == msg_t::COMIS_STS)
    {
        const query_commission_result & qd = *((const query_commission_result*)msg.buf);
        storage_->append(qd);
    }
    else if(msg.type == msg_t::POS_STS)
    {
        const query_position_t & qd = *((const query_position_t*)msg.buf);
        storage_->append(qd);
    }
    else
    {
        return;
    }
	
}

