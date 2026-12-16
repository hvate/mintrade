/*
 * 2026 Hvate
 * All rights reserved.
 *
 * query_dumper_t — 查询结果落盘：向 Td 发查询（持仓、手续费等），把查询结果的 protobuf 追加写进 db 的一个文件。
 */
#ifndef __PLOUTUS_PRICER_QUERY_DUMPER_T__
#define __PLOUTUS_PRICER_QUERY_DUMPER_T__

#include "ploutus/protobuf/db_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <memory>

namespace ploutus
{
    namespace pricer
    {
        class query_dumper_t final : public i::receptor_i, public std::enable_shared_from_this<query_dumper_t>
        {
            private:
                typedef std::shared_ptr<protobuf::db_t> db_ptr_t;
                typedef std::shared_ptr<protobuf::storage_t> storage_ptr_t;

            private:
                query_dumper_t(std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string& filename);

            public:
                static std::shared_ptr<query_dumper_t> new_query_dumper(std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string& filename);
                void query_action(const int& kind, const std::string& instr);
                ~query_dumper_t(void);
                query_dumper_t(const query_dumper_t&) = delete;
                query_dumper_t& operator = (const query_dumper_t&) = delete;

                void query_position();
                void query_contract(const std::string& contract);
                virtual void recv(const protobuf::msg_t& msg) override final;

            private:
                db_ptr_t db_;
                storage_ptr_t storage_;
                std::shared_ptr<i::sender_i> sender_;
                std::shared_ptr<i::sender_i> dumper_;
        };
    }
}

#endif
