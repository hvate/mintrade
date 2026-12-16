/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — CTP 行情适配器，订阅、接收 tick 并发布 market_data。
 */
#ifndef __CTP_MD_EXCHANGE_T__
#define __CTP_MD_EXCHANGE_T__

#include "ploutus/log/logger_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/exchange/md_dispatch_options_t.h"

#include <memory>
#include <string>

namespace ctp
{
    class md_exchange_t final : public ploutus::i::sender_i, public ploutus::i::lifecycle_i
    {
        public:
            md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const size_t& threads = 0);

            /**
             * 指定分发线程：几个线程、柜台回调线程和分发线程绑哪些核、没活时怎么等。
             * @param dispatch 分发线程配置，见 md_dispatch_options_t
             */
            md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password,
                const ploutus::exchange::md_dispatch_options_t& dispatch);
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
