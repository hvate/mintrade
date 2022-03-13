/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_PRICER_QUERY_DUMPER_T__
#define __PLOUTUS_PRICER_QUERY_DUMPER_T__

#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/protobuf/db_t.h"
#include "src/ploutus/protobuf/msg_t.h"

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
            ~query_dumper_t(void);
            query_dumper_t(const query_dumper_t&) = delete;
            query_dumper_t& operator = (const query_dumper_t&) = delete;

        public:
            void query_position();
            void query_contract(const std::string& contract);
            virtual void recv(const protobuf::msg_t& msg) override final;
            void query_action(const int& kind, const std::string& instr);

        private:
            db_ptr_t db_;
            storage_ptr_t storage_;
            std::shared_ptr<i::sender_i> sender_;
            std::shared_ptr<i::sender_i> dumper_;
        };
    }
}


#endif
