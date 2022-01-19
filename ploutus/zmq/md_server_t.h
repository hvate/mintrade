/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __ZMP_MD_AMQP_T__
#define __ZMP_MD_AMQP_T__

#include <ploutus/i/sender_i.h>
#include <memory>
#include <string>
#include <cassert>

namespace zmq
{
    class md_server_t final: public ploutus::i::sender_i
    {
    public:
        md_server_t(
            const std::string & svr_addr,
            const std::string & pub_addr,
            std::shared_ptr<ploutus::i::sender_i> exchange);
        md_server_t(
            const std::string & addr,
            std::shared_ptr<ploutus::i::sender_i> exchange);
        md_server_t(const md_server_t &) = delete;
        md_server_t & operator = (const md_server_t &) = delete;
        ~md_server_t();
        virtual void send(
            ploutus::protobuf::msg_t & req,
            std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            assert(false);
        }
    private:
        class server_imp_t;
        std::unique_ptr<server_imp_t> impl_;
    };
}

#endif
