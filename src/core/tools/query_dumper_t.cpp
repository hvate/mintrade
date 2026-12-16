/*
 * 2026 Hvate
 * All rights reserved.
 *
 * query_dumper_t 实现 — 发 QUE_ORD 查询，按结果类型追加写入文件。
 */

#include "query_dumper_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::pricer;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;

query_dumper_t::query_dumper_t(std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string& filename) 
  : db_(db)
{
    assert(sender);
    dumper_ = sender;
    storage_ = db_->get_storage(filename);
}

std::shared_ptr<query_dumper_t> query_dumper_t::new_query_dumper(std::shared_ptr<sender_i> sender, db_ptr_t db, const std::string& filename)
{
    auto dumper = std::shared_ptr<query_dumper_t>(new query_dumper_t(sender, db, filename));
    return dumper;
}

void query_dumper_t::query_action(const int& kind, const std::string& instr)
{
    query_order_t query;
    query.set_contract(instr);
    query.set_kind(query_order_t::type_t(kind));
    msg_t msg = { msg_t::QUE_ORD, &query};
    dumper_->send(msg, shared_from_this());
}

void query_dumper_t::query_position()
{
    query_action(static_cast<int>(query_order_t::POSITION), "");
}

void query_dumper_t::query_contract(const std::string& contract)
{
    query_action(static_cast<int>(query_order_t::COMMISS), contract);
}

query_dumper_t::~query_dumper_t(void)
{
}

void query_dumper_t::recv(const protobuf::msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::DEPTH_STS:
        {
            const query_depth_result& qd = *((const query_depth_result*)msg.buf);
            storage_->append(qd);
            break;
        }

        case msg_t::INSTR_STS:
        {
            const query_instrument_result& qd = *((const query_instrument_result*)msg.buf);
            storage_->append(qd);
            break;
        }

        case msg_t::COMIS_STS:
        {
            const query_commission_result& qd = *((const query_commission_result*)msg.buf);
            storage_->append(qd);
            break;
        }

        case msg_t::POS_STS:
        {
            const query_position_t& qd = *((const query_position_t*)msg.buf);
            if (qd.has_succeed() && !qd.succeed())
            {
                PLOUTUS_LOGW("[query_dumper] position query failed, skip append");
                return;
            }

            storage_->append(qd);
            break;
        }

        default:
            return;
    }
}

