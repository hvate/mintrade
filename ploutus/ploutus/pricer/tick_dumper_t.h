/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_PRICER_TICK_DUMPER_T__
#define __PLOUTUS_PRICER_TICK_DUMPER_T__

#include "../i/receptor_i.h"
#include "../i/sender_i.h"
#include "../protobuf/db_t.h"
#include "../protobuf/msg_t.h"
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
            static std::shared_ptr<tick_dumper_t> new_tick_dumper(
                std::shared_ptr<i::sender_i> sender,
                db_ptr_t db,
                const std::string & instr,
                int level);
            ~tick_dumper_t(void);
            tick_dumper_t(const tick_dumper_t &) = delete;
            tick_dumper_t & operator = (const tick_dumper_t &) = delete;
            virtual void recv(const protobuf::msg_t & msg) override final;
        private:
            db_ptr_t db_;
            storage_ptr_t storage_;
            std::string date_;
        };
    }
}


#endif
