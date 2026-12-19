/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — 单测用 fake 交易 adapter（strategy 命名空间）。
 */
#ifndef __STR_FAKE_TD_EXCHANGE_T__
#define __STR_FAKE_TD_EXCHANGE_T__

#include <ploutus/interface/sender_i.h>
#include <ploutus/protobuf/msg_t.h>
#include <protobuf/order_t.pb.h>
#include <memory>
#include <string>

namespace strategy
{
    namespace fake
    {
        class td_exchange_t : public ploutus::i::sender_i
        {
            public:
                td_exchange_t(bool auto_accept = true);
                td_exchange_t(const td_exchange_t&) = delete;
                td_exchange_t& operator = (const td_exchange_t&) = delete;
                ~td_exchange_t();
                virtual void send(
                        ploutus::protobuf::msg_t& req,
                        std::shared_ptr<ploutus::i::receptor_i> receptor) override;
                void on_order(uint64_t id, int status, int64_t volume, int64_t cancel, double price, bool done);
                void on_order(uint64_t id, int status, int64_t filled_volume, bool done);
                /* 返回该次委托对应的实际模拟柜台编号。 */
                uint64_t order_id(int32_t logical_id);
                bool dequeue(ploutus::protobuf::place_order_t& place);
                bool dequeue(ploutus::protobuf::cancel_order_t& abort);
            private:
                class exchange_imp_t;
                std::unique_ptr<exchange_imp_t> impl_;
        };
    }

} // namespace strategy

#endif
