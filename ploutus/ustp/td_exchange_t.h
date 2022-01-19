/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __USTP_TD_EXCHANGE_T__
#define __USTP_TD_EXCHANGE_T__

#include <ploutus/i/sender_i.h>
#include <ploutus/protobuf/msg_t.h>
#include <memory>
#include <string>

namespace ustp
{
    class td_exchange_t final : public ploutus::i::sender_i
    {
    public:
        td_exchange_t(
            const std::string & ip,
            const std::string & broker,
            const std::string & user,
            const std::string & password,
            const std::string & exchange,
            const std::string & investor);
        td_exchange_t(const td_exchange_t &) = delete;
        td_exchange_t & operator = (const td_exchange_t &) = delete;
        ~td_exchange_t();
        virtual void send(
            ploutus::protobuf::msg_t & req,
            std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
    private:
        class exchange_imp_t;
        std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
