/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __AMQP_MSG_T__
#define __AMQP_MSG_T__

#include <amqp.h>

namespace amqp
{
    class msg_t
    {
    public:
        class prop_t
        {
        public:
            enum key_t
            {
                PERSISTENT
            };

        public:
            prop_t();
            prop_t(const amqp_basic_properties_t & prop);
            prop_t(const prop_t * const prop);
            const amqp_basic_properties_t * to_amqp() const;
            void set(const key_t & key, bool enabled, bool value = true);
            void get(const key_t & key, bool &enabled, bool &value) const;

        private:
            bool is_null() const;

        private:
            amqp_basic_properties_t amqp_prop_;
        };

        class body_t
        {
        public:
            body_t(const void * const content = nullptr, const size_t & len = 0);
            body_t(const amqp_bytes_t & body);
            amqp_bytes_t to_amqp() const;
            void set(const void * const content, const size_t & len);
            void get(const void * &content, size_t & len) const;

        private:
            const void * content_;
            size_t len_;
        };

        msg_t(const body_t & body, const prop_t * const prop = nullptr);
        msg_t(const amqp_message_t & msg);
        body_t get_body() const;
        void set_body(const body_t & body);
        prop_t get_prop() const;
        void set_prop(const prop_t * const prop);

    private:
        body_t body_;
        prop_t prop_;
    };
}

#endif

