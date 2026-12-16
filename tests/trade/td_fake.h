/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — 单测用 fake 交易 adapter。
 */
#ifndef __FAKE_TD_EXCHANGE_T__
#define __FAKE_TD_EXCHANGE_T__

#include <ploutus/protobuf/msg_t.h>
#include <ploutus/interface/sender_i.h>

#include <memory>
#include <string>

namespace fake
{
    class td_exchange_t final : public ploutus::i::sender_i
    {
        public:
            td_exchange_t();
            td_exchange_t(const td_exchange_t&) = delete;
            td_exchange_t& operator = (const td_exchange_t&) = delete;
            ~td_exchange_t();
            virtual void send(
                ploutus::protobuf::msg_t& req,
                std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
            void on_order(uint64_t id, int status, uint64_t volume, bool done);
            void on_trade(uint64_t id, uint64_t volume, double price);
        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };

} // namespace fake

#endif
