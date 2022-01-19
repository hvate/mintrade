/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __ZMQ_MD_EXCHANGE_T__
#define __ZMQ_MD_EXCHANGE_T__

#include <ploutus/i/sender_i.h>
#include <memory>
#include <string>

namespace zmq
{
    class md_exchange_t final : public ploutus::i::sender_i
    {
    public:
        md_exchange_t(
                const std::string & sub_addr,
                const std::string & svr_addr,
                const size_t & threads = 96);
        md_exchange_t(
                const std::string & addr,
                const size_t & threads = 96);
        md_exchange_t(const md_exchange_t &) = delete;
        md_exchange_t & operator = (const md_exchange_t &) = delete;
        ~md_exchange_t();
        virtual void send(
            ploutus::protobuf::msg_t & req,
            std::shared_ptr<ploutus::i::receptor_i> receptor) final;
    private:
        class exchange_imp_t;
        std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
