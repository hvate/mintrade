/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __AMQP_MD_AMQP_T__
#define __AMQP_MD_AMQP_T__

#include <ploutus/i/sender_i.h>
#include <memory>
#include <string>

namespace amqp
{
    class md_server_t final : public ploutus::i::sender_i
    {
    public:
        md_server_t(
            const std::string & host,
            const int & port,
            const std::string & user,
            const std::string & password,
            std::shared_ptr<ploutus::i::sender_i> exchange);
        md_server_t(const md_server_t &) = delete;
        md_server_t & operator = (const md_server_t &) = delete;
        ~md_server_t();
        virtual void send(
            ploutus::protobuf::msg_t & req,
            std::shared_ptr<ploutus::i::receptor_i> receptor) final;
    private:
        class server_imp_t;
        std::unique_ptr<server_imp_t> impl_;
    };
}

#endif
