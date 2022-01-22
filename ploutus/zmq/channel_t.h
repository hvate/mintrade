/* 
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __ZMP_CHANNEL_T__
#define __ZMP_CHANNEL_T__

#include "msg_t.h"
#include <memory>
#include <thread>
#include <string>

#include <ploutus/log/logger_t.h>

namespace zmq
{
    class channel_t
    {
        public:
            enum mode_t
            {
                PUSHER,
                PULLER,
                PUBLISHER,
                SUBSCRIBER
            };

        public:
            channel_t(const std::string & addr, mode_t mode, bool is_svr);
            channel_t(const channel_t &) = delete;
            channel_t & operator = (const channel_t &) = delete;
            ~channel_t();
            void term();
            void send(const msg_t &msg, const void * buf, size_t len, bool more = false); 
            void send(const void * buf, size_t len, bool more = false);
            virtual void on_recv(const msg_t &msg, const void *buf, size_t len);
            void filter(const msg_t &msg, const void * buf = nullptr, size_t len = 0);
            void unfilter(const msg_t &msg, const void * buf = nullptr, size_t len = 0);

        private:
            channel_t(const std::string & addr, int type, bool is_svr);
            void do_thread();
            int do_recv();

        private:
            void * ctx_;
            void * sock_;
            std::unique_ptr<uint8_t[]> buf_;
            std::unique_ptr<std::thread> thread_;
    };
}

#endif

