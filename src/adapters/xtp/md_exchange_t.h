/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 中泰 XTP 行情适配器，订阅、接收 tick 并发布 market_data。
 */
#ifndef __XTP_MD_EXCHANGE_T__
#define __XTP_MD_EXCHANGE_T__

#include <ploutus/log/logger_t.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/lifecycle_i.h>

#include <memory>
#include <string>

namespace xtp
{
    class md_exchange_t final : public ploutus::i::sender_i, public ploutus::i::lifecycle_i
    {
        public:
            md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& threads = 0);
            md_exchange_t(const md_exchange_t&) = delete;
            md_exchange_t& operator = (const md_exchange_t&) = delete;
            ~md_exchange_t();

            virtual void send(ploutus::protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
            /** 断开柜台 API 并停掉本适配器的线程（FTDC 模板 shutdown）；幂等，不得在柜台回调线程上调用 */
            void shutdown() override;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
