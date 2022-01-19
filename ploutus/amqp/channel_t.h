/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __AMQP_CHANNEL_T__
#define __AMQP_CHANNEL_T__

#include "msg_t.h"
#include <amqp.h>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <string>
#include <utility>
#include <atomic>
#include <map>

namespace amqp
{
    class channel_t
    {
    public:
        class consumer_i
        {
        public:
            virtual void consume(const msg_t & msg) = 0;
            virtual ~consumer_i();
        };
    private:
        typedef std::pair<std::string, std::string> exchange_route_t;
        typedef std::map<exchange_route_t, std::shared_ptr<consumer_i>> consumers_t;
    public:
        static const char * const AMQ_DIRECT;
        static const char * const AMQ_TOPIC;
    public:
        channel_t(
            const std::string & host,
            const int & port,
            const std::string & user,
            const std::string & password);
        channel_t(const channel_t &) = delete;
        channel_t & operator = (const channel_t &) = delete;
        ~channel_t();
        void produce(
            const char * exchange,
            const char * route,
            const msg_t & msg);
        void add_consumer(
            const char * exchange, 
            const char * route,
            std::shared_ptr<consumer_i> consumer);
    private:
        void do_add_consumer(
            const exchange_route_t & key,
            std::shared_ptr<consumer_i> consumer);
        void do_thread();
    private:
        amqp_connection_state_t conn_;
        amqp_bytes_t queue_name_;
        std::shared_ptr<std::thread> thread_;
        std::atomic<bool> thread_running_;

        consumers_t consumers_;
        consumers_t waiting_consumers_;
        std::mutex waiting_consumers_mutex_;
    };
}

#endif

