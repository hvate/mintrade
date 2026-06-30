/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — rem 行情 adapter，订阅/接收 tick 并发布 market_data。
 */
#ifndef __REM_MD_EXCHANGE_T__
#define __REM_MD_EXCHANGE_T__

#include <ploutus/interface/sender_i.h>

#include <memory>
#include <string>

namespace rem
{
    class md_exchange_t final : public ploutus::i::sender_i
    {
        public:
            md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& threads = 0);
            md_exchange_t(const md_exchange_t &) = delete;
            md_exchange_t & operator = (const md_exchange_t &) = delete;
            ~md_exchange_t();
            virtual void send(ploutus::protobuf::msg_t & msg, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
