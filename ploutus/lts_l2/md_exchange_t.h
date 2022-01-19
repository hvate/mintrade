/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __LTS_L2_MD_EXCHANGE_T__
#define __LTS_L2_MD_EXCHANGE_T__


#include <ploutus/i/sender_i.h>
#include <ploutus/log/logger_t.h>
#include <memory>
#include <string>

namespace lts_l2
{
    class md_exchange_t final : public ploutus::i::sender_i
    {
    public:
        md_exchange_t(
            const std::string & ip,
            const std::string & broker,
            const std::string & user,
            const std::string & password,
            std::shared_ptr<ploutus::log::logger_t> logger,
            const std::string & location = "SSE",
            const size_t & threads = 96);
        md_exchange_t(const md_exchange_t &) = delete;
        md_exchange_t & operator = (const md_exchange_t &) = delete;
        ~md_exchange_t();
        virtual void send(
            std::shared_ptr<ploutus::fix::message_i> req,
            std::shared_ptr<ploutus::i::receptor_i> receptor) final;
    private:
        class exchange_imp_t;
        std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
