/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_SIGNAL_TESTER_T__
#define __PLOUTUS_SIGNAL_TESTER_T__

#include "../i/receptor_i.h"
#include "../i/sender_i.h"
#include "../protobuf/db_t.h"
#include <memory>
namespace ploutus
{
    namespace pricer
    {
        class signal_tester_t final : public i::receptor_i
        {
        private:
            typedef std::shared_ptr<protobuf::db_t> db_ptr_t;
            typedef std::shared_ptr<protobuf::storage_t> storage_ptr_t;
        private:
            signal_tester_t(db_ptr_t db);
        public:
            static std::shared_ptr<tick_dumper_t> new_signal_tester(
                std::shared_ptr<i::sender_i> sender,
                db_ptr_t db,
                const std::string & instr);
            ~signal_tester_t(void);
            signal_tester_t(const signal_tester_t &) = delete;
            signal_tester_t & operator = (const signal_tester_t &) = delete;
            virtual void recv(std::shared_ptr<fix::message_i> rsp) final;
            virtual void fast_recv(const void * raw) final;
        private:
            db_ptr_t db_;
            storage_ptr_t storage_;
            std::string date_;
        };
    }
}


#endif
