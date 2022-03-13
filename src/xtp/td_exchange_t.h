/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __XTP_TD_EXCHANGE_T__
#define __XTP_TD_EXCHANGE_T__

#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/protobuf/msg_t.h"

#include <memory>

namespace xtp
{
    class td_exchange_t final : public ploutus::i::sender_i
    {
    public:
        td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange);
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
