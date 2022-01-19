/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#pragma once

#include <ploutus/i/sender_i.h>
#include <ploutus/log/logger_t.h>
#include <memory>
#include <string>

namespace remd
{
    class md_exchange_t final: public ploutus::i::sender_i
    {
        public:
            md_exchange_t(
                    const std::string &ip,
                    const std::string &broker,
                    const std::string &user,
                    const std::string &passwd,
                    const std::string &exchange,
                    const size_t & threads = 96);
            md_exchange_t(const md_exchange_t &) = delete;
            md_exchange_t & operator = (const md_exchange_t &) = delete;
            ~md_exchange_t();
            virtual void send(
                    ploutus::protobuf::msg_t & msg,
                    std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}
