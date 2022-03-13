/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_PRICER_CALLBACK_MARKET_T__
#define __PLOUTUS_PRICER_CALLBACK_MARKET_T__

#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/protobuf/order_t.pb.h"

#include <mutex>
#include <atomic>
#include <string>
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
            callback_market_t(std::shared_ptr<ploutus::i::sender_i> market, void (*callback)(uint32_t, const char *, size_t));
            ~callback_market_t(void);
            callback_market_t(const callback_market_t&) = delete;
            callback_market_t& operator = (const callback_market_t&) = delete;

        public:
            void kill();
            void unsubscribe();
            void subscribe(const std::string& contract, int data_type);

        private:
            virtual void recv(const protobuf::msg_t & msg) override final;

        private:
            std::shared_timed_mutex mutex_;
            std::weak_ptr<ploutus::i::sender_i> market_;
            void (*callback_)(uint32_t, const char*, size_t);
        };
    }
}
#endif
