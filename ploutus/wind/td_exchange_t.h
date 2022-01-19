/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Jun Xie
 */
#ifndef TD_EXCHANGE_T_H_
#define TD_EXCHANGE_T_H_
#include <ploutus/i/sender_i.h>
#include <ploutus/log/logger_t.h>
#include <memory>
#include <string>
namespace wind {

    class td_exchange_t final : public ploutus::i::sender_i
    {
        public:
            td_exchange_t(
                const std::string & ip,
                const std::string & broker,
                const std::string & user,
                const std::string & password,
                const std::string & exchange,
                const std::string & stockAccount);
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

} /* namespace wind */

#endif /* TD_EXCHANGE_T_H_ */
