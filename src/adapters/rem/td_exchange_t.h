/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — 盛立 REM 交易适配器（EES），报单、撤单、查询转发到柜台。
 */
#ifndef __REM_TD_EXCHANGE_T__
#define __REM_TD_EXCHANGE_T__

#include <ploutus/protobuf/msg_t.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/lifecycle_i.h>
#include <ploutus/interface/td_session_source_i.h>

#include <memory>
#include <string>

namespace rem
{
    class td_exchange_t final : public ploutus::i::sender_i, public ploutus::i::lifecycle_i,
        public ploutus::i::td_session_source_i
    {
        public:
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor, const std::string& appid, const std::string& authcode);
            td_exchange_t(const td_exchange_t&) = delete;
            td_exchange_t& operator = (const td_exchange_t&) = delete;
            ~td_exchange_t();
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
            /** 断开柜台 API 并停掉本适配器的线程（FTDC 模板 shutdown）；幂等，不得在柜台回调线程上调用 */
            void shutdown() override;
            /** 连上前置、登录成功 / 失败、断线时推 TD_SESSION（FTDC 模板） */
            void set_session_receptor(const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
