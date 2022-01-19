/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_PRICER_BROKER_T__
#define __PLOUTUS_PRICER_BROKER_T__

#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "../time/calendar_time_t.h"
#include <string>
#include <mutex>
#include <memory>
#include <atomic>

namespace ploutus
{
    namespace pricer
    {
        class broker_t :
            public i::receptor_i,
            public std::enable_shared_from_this<broker_t>
        {
        public:
            class client_i
            {
            public:
                virtual void notify_result(
                    bool succeed,
                    const int & position,
                    const double & price,
                    const time::calendar_time_t & time) = 0;
            };
        public:
            broker_t(
                std::weak_ptr<ploutus::i::sender_i> trader,
                const std::string & instrument);
            void set_client(std::weak_ptr<client_i> client)
            {
                client_ = client;
            }
            ~broker_t(void);
            broker_t(const broker_t &) = delete;
            broker_t & operator = (const broker_t &) = delete;
            virtual void recv(std::shared_ptr<fix::message_i> rsp) override final;
            void open(
                const double & price,
                const uint64_t & volume,
                const int & to_position,
                const time::calendar_time_t & time);
            void close(
                const double & price,
                const uint64_t & volume,
                const int & from_position,
                const time::calendar_time_t & time);
        private:
            std::weak_ptr<ploutus::i::sender_i> trader_;
            std::weak_ptr<client_i> client_;
            const std::string instrument_;
            std::atomic<uint64_t> cl_ord_;
        };
    }
}
#endif
