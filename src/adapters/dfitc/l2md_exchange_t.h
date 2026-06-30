/*
 * 2026 Hvate
 * All rights reserved.
 *
 * l2md_exchange_t — dfitc 行情 adapter，订阅/接收 tick 并发布 market_data。
 */
#ifndef __DFITC_L2MD_EXCHANGE_T__
#define __DFITC_L2MD_EXCHANGE_T__

#include <ploutus/interface/sender_i.h>

#include <memory>
#include <string>

namespace dfitc
{
    class l2md_exchange_t final : public ploutus::i::sender_i
    {
        public:
            l2md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const size_t& threads = 96);
            l2md_exchange_t(const l2md_exchange_t &) = delete;
            l2md_exchange_t & operator = (const l2md_exchange_t &) = delete;
            ~l2md_exchange_t();
            virtual void send(ploutus::protobuf::msg_t & msg, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
