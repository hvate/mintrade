/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_PRICER_QUERY_DUMPER_T__
#define __PLOUTUS_PRICER_QUERY_DUMPER_T__

#include "../i/receptor_i.h"
#include "../i/sender_i.h"
#include "../protobuf/db_t.h"
#include "../protobuf/msg_t.h"
#include <memory>
namespace ploutus
{
    namespace pricer
    {
        class query_dumper_t final : public i::receptor_i,
            public std::enable_shared_from_this<query_dumper_t>
        {
        private:
            typedef std::shared_ptr<protobuf::db_t> db_ptr_t;
            typedef std::shared_ptr<protobuf::storage_t> storage_ptr_t;
        private:
            query_dumper_t(std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string &filename);
        public:
            static std::shared_ptr<query_dumper_t> new_query_dumper(
                std::shared_ptr<i::sender_i> sender,
                db_ptr_t db,
                const std::string & filename);
            void query_action(const int &kind, const std::string &instr);
            ~query_dumper_t(void);
            query_dumper_t(const query_dumper_t &) = delete;
            query_dumper_t & operator = (const query_dumper_t &) = delete;
            virtual void recv(const protobuf::msg_t & msg) override final;
            void query_contract(const std::string & contract);
            void query_position();
        private:
            std::shared_ptr<i::sender_i> sender_;
            db_ptr_t db_;
            storage_ptr_t storage_;
            std::shared_ptr<i::sender_i> dumper_;
        };
    }
}


#endif
