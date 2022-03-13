/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "tick_dumper_t.h"
#include "src/ploutus/log/logger_t.h"
#include "src/ploutus/time/calendar_time_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"
#include <assert.h>

using namespace ploutus::pricer;
using ploutus::i::sender_i;
using ploutus::log::logger_t;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;

tick_dumper_t::tick_dumper_t(db_ptr_t db) 
    : db_(db)
{
}

std::shared_ptr<tick_dumper_t> tick_dumper_t::new_tick_dumper(std::shared_ptr<sender_i> sender, db_ptr_t db, const std::string& instr, int level)
{
    subscription_t subscription; 
    subscription.set_name(instr);
    subscription.set_data_type(level);
    subscription.set_is_local(false);
    msg_t msg = { msg_t::SUB_MKT, &subscription };
    auto dumper = std::shared_ptr<tick_dumper_t>(new tick_dumper_t(db));
    sender->send(msg, dumper);
    return dumper;
}

tick_dumper_t::~tick_dumper_t(void)
{
}

void tick_dumper_t::recv(const protobuf::msg_t& msg)
{
    if (msg.type != msg_t::PUB_MKT)
    {
        return;
    }
    const market_data_t & md = *((const market_data_t*)msg.buf);
    auto date = md.tradingday();
    
    if (date != date_)
    {
        storage_ = db_->get_storage(date);
        date_ = date;
    }
    storage_->append(md);
}

