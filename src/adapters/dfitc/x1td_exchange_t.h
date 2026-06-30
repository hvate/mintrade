/*
 * 2026 Hvate
 * All rights reserved.
 *
 * x1td_exchange_t — dfitc 交易 adapter，报单/撤单/查询转发至柜台。
 */
#ifndef __DFITC_X1TD_EXCHANGE_T__
#define __DFITC_X1TD_EXCHANGE_T__

#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"

#include <memory>
#include <string>

namespace dfitc
{
    class x1td_exchange_t final : public ploutus::i::sender_i
    {
        public:
            x1td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password);
            x1td_exchange_t(const x1td_exchange_t&) = delete;
            x1td_exchange_t& operator = (const x1td_exchange_t&) = delete;
            ~x1td_exchange_t();
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
