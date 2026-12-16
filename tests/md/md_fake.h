/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 单测用 fake 行情 adapter。
 */
#ifndef __FAKE_MD_EXCHANGE_T__
#define __FAKE_MD_EXCHANGE_T__

#include <memory>
#include <string>
#include <protobuf/market_data_t.pb.h>
#include <ploutus/interface/sender_i.h>

namespace fake
{
    class md_exchange_t final : public ploutus::i::sender_i
    {
        public:
            md_exchange_t();
            md_exchange_t(const md_exchange_t&) = delete;
            md_exchange_t& operator = (const md_exchange_t&) = delete;
            ~md_exchange_t();
            virtual void send(
                ploutus::protobuf::msg_t& msg,
                std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
            void on_data(const ploutus::protobuf::market_data_t& md);
            std::vector<std::string> get_uns();

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };

} // namespace fake

#endif
