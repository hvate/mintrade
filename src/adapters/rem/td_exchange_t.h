/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — rem 交易 adapter，报单/撤单/查询转发至柜台。
 */
#ifndef __REM_TD_EXCHANGE_T__
#define __REM_TD_EXCHANGE_T__

#include <ploutus/interface/sender_i.h>
#include <ploutus/protobuf/msg_t.h>

#include <memory>
#include <string>

namespace rem
{
    class td_exchange_t final : public ploutus::i::sender_i
    {
        public:
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor, const std::string& appid, const std::string& authcode);
            td_exchange_t(const td_exchange_t &) = delete;
            td_exchange_t & operator = (const td_exchange_t &) = delete;
            ~td_exchange_t();
            virtual void send(ploutus::protobuf::msg_t & req, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
