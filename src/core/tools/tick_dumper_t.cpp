/*
 * 2026 Hvate
 * All rights reserved.
 *
 * tick_dumper_t 实现 — 订阅行情，交易日变化时换文件，逐笔追加写入。
 */

#include "tick_dumper_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::pricer;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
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
    
    // 请求：type = SUB_MKT，buf = subscription_t*
    // 回调：receptor = tick_dumper_t（自己）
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
    if (msg.type != msg_t::PUB_MKT) return;

    const market_data_t& md = *((const market_data_t*)msg.buf);
    auto date = md.tradingday();
    
    if (date != date_)
    {
        storage_ = db_->get_storage(date);
        date_ = date;
    }

    storage_->append(md);
}

