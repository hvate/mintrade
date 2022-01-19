/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_PRICER_CALLBACK_MARKET_T__
#define __PLOUTUS_PRICER_CALLBACK_MARKET_T__

#include "../protobuf/msg_t.h"
#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "protobuf/order_t.pb.h"

#include <atomic>
#include <string>
#include <mutex>
#include <shared_mutex>

namespace ploutus
{
    namespace pricer
    {
        class callback_market_t:
            public i::receptor_i,
            public std::enable_shared_from_this<callback_market_t>
        {
        public:
            callback_market_t(
                std::shared_ptr<ploutus::i::sender_i> market,
                void (*callback)(uint32_t, const char *, size_t));
            ~callback_market_t(void);
            callback_market_t(const callback_market_t &) = delete;
            callback_market_t & operator = (const callback_market_t &) = delete;
            void kill();
            void subscribe(const std::string & contract, int data_type);
            void unsubscribe();
        private:
            virtual void recv(const protobuf::msg_t & msg) override final;
        private:
            std::weak_ptr<ploutus::i::sender_i> market_;
            void (*callback_)(uint32_t, const char*, size_t);
            std::shared_timed_mutex mutex_;
        };
    }
}
#endif
