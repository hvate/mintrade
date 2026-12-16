/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_market_t — 行情的 C 回调封装：订阅、退订合约行情，把 PUB_MKT / ACK_MKT / AKU_MKT 序列化成 protobuf 字节交给回调函数（供 Python 等非 C++ 宿主使用）。
 */
#ifndef __PLOUTUS_PRICER_CALLBACK_MARKET_T__
#define __PLOUTUS_PRICER_CALLBACK_MARKET_T__

#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <mutex>
#include <atomic>
#include <string>
#include <shared_mutex>

namespace ploutus
{
    namespace pricer
    {
        class callback_market_t : public i::receptor_i, public std::enable_shared_from_this<callback_market_t>
        {
            public:
                callback_market_t(std::shared_ptr<ploutus::i::sender_i> market, void (*callback)(uint32_t, const char*, size_t));
                ~callback_market_t(void);
                callback_market_t(const callback_market_t&) = delete;
                callback_market_t& operator = (const callback_market_t&) = delete;

                void kill();
                void unsubscribe();
                void subscribe(const std::string& contract, int data_type);

            private:
                std::shared_timed_mutex mutex_;
                std::weak_ptr<ploutus::i::sender_i> market_;

            private:
                void (*callback_)(uint32_t, const char*, size_t);
                virtual void recv(const protobuf::msg_t& msg) override final;
        };
    }
}
#endif
