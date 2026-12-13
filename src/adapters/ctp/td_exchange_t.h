/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — ctp 交易 adapter，报单/撤单/查询转发至柜台。
 */
#ifndef __CTP_TD_EXCHANGE_T__
#define __CTP_TD_EXCHANGE_T__

#include "ploutus/log/logger_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/interface/order_recovery_i.h"
#include "ploutus/interface/td_session_source_i.h"
#include "ploutus/interface/external_order_source_i.h"

#include <memory>
#include <string>

class CThostFtdcTraderApi;

namespace ctp
{
    class td_exchange_t final : public ploutus::i::sender_i, public ploutus::i::lifecycle_i, public ploutus::i::order_recovery_i,
        public ploutus::i::external_order_source_i, public ploutus::i::td_session_source_i
    {
        public:
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password);
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode);
            // 用给定的柜台 API 实例（单测里的假实现）代替新建的 CTP API；本对象接管它，shutdown 时 Release
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, CThostFtdcTraderApi* api);

            td_exchange_t(const td_exchange_t&) = delete;
            td_exchange_t& operator = (const td_exchange_t&) = delete;
            ~td_exchange_t();
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
            // 断开柜台 API 并停掉本适配器的线程（FTDC 模板 shutdown）；幂等，不得在柜台回调线程上调用
            void shutdown() override;

            void reconcile_order(uint64_t td_id, const std::string& session, const std::string& contract,
                const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;

            void set_external_order_receptor(const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;
            // 连上前置、登录成功 / 失败、断线时推 TD_SESSION
            void set_session_receptor(const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
