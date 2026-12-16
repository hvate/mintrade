/*
 * 2026 Hvate
 * All rights reserved.
 *
 * tick_dumper_t — 行情落盘：订阅一个合约的行情，按交易日把每笔 market_data_t 追加写进 db 的当日文件。
 */
#ifndef __PLOUTUS_PRICER_TICK_DUMPER_T__
#define __PLOUTUS_PRICER_TICK_DUMPER_T__

#include "ploutus/protobuf/db_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <memory>

namespace ploutus
{
    namespace pricer
    {
        class tick_dumper_t final : public i::receptor_i
        {
            private:
                typedef std::shared_ptr<protobuf::db_t> db_ptr_t;
                typedef std::shared_ptr<protobuf::storage_t> storage_ptr_t;

            private:
                tick_dumper_t(db_ptr_t db);

            public:
                static std::shared_ptr<tick_dumper_t> new_tick_dumper(std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string& instr, int level);
                ~tick_dumper_t(void);
                tick_dumper_t(const tick_dumper_t&) = delete;
                tick_dumper_t& operator = (const tick_dumper_t&) = delete;
                virtual void recv(const protobuf::msg_t& msg) override final;

            private:
                db_ptr_t db_;
                std::string date_;
                storage_ptr_t storage_;
        };
    }
}

#endif
