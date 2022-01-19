/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __LTS_QD_EXCHANGE_T__
#define __LTS_QD_EXCHANGE_T__

#include <ploutus/i/sender_i.h>
#include <ploutus/log/logger_t.h>
#include <memory>
#include <string>

namespace lts
{
    class qd_exchange_t final: public ploutus::i::sender_i
    {
    public:
        qd_exchange_t(
            const std::string & ip,
            const std::string & broker,
            const std::string & user,
            const std::string & password,
            const std::string & product,
            const std::string & auth,
            std::shared_ptr<ploutus::log::logger_t> logger);
        qd_exchange_t(const qd_exchange_t &) = delete;
        qd_exchange_t & operator = (const qd_exchange_t &) = delete;
        ~qd_exchange_t();
    private:
        virtual void send(
            std::shared_ptr<ploutus::fix::message_i> req,
            std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
        }
    private:
        class qd_imp_t;
        std::unique_ptr<qd_imp_t> impl_;
    };
}

#endif
