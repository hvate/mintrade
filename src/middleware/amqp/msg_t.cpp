/*
 * 2026 Hvate
 * All rights reserved.
 *
 * msg_t 实现 — body_t / prop_t 与 amqp_message_t 互转。
 */

#include "msg_t.h"
#include <assert.h>

using namespace amqp;

msg_t::prop_t::prop_t()
{
    amqp_prop_._flags = 0;
}

msg_t::prop_t::prop_t(const amqp_basic_properties_t& prop)
  : amqp_prop_(prop)
{
}

msg_t::prop_t::prop_t(const prop_t* const prop)
{
    if (!prop)
    {
        amqp_prop_._flags = 0;
        return;
    }
    amqp_prop_ = prop->amqp_prop_;
}

const amqp_basic_properties_t* msg_t::prop_t::to_amqp() const
{
    if (is_null()) return nullptr;
    return &amqp_prop_;
}

void msg_t::prop_t::set(const key_t& key, bool enabled, bool value)
{
    assert(key == PERSISTENT);
    if (enabled) amqp_prop_._flags |= AMQP_BASIC_DELIVERY_MODE_FLAG;

    amqp_prop_.delivery_mode = (value ? 2 : 1);
}

void msg_t::prop_t::get(const key_t& k, bool& enabled, bool& value) const
{
    assert(k == PERSISTENT);
    enabled = ((amqp_prop_._flags & AMQP_BASIC_DELIVERY_MODE_FLAG) != 0);
    value = (amqp_prop_.delivery_mode == 2);
}

bool msg_t::prop_t::is_null() const
{
    return (amqp_prop_._flags == 0);
}

msg_t::body_t::body_t(const void* const content, const size_t& len)
  : len_(len), content_(content)
{
}

msg_t::body_t::body_t(const amqp_bytes_t& body)
  : len_(body.len), content_(body.bytes)
{
}

amqp_bytes_t msg_t::body_t::to_amqp() const
{
    amqp_bytes_t bytes = { len_, const_cast<void*>(content_) };
    return bytes;
}

void msg_t::body_t::set(const void* content, const size_t& len)
{
    content_ = content;
    len_ = len;
}

void msg_t::body_t::get(const void*& content, size_t& len) const
{
    content = content_;
    len = len_;
}

msg_t::msg_t(const body_t& body, const prop_t* const prop)
  : body_(body), prop_(prop)
{
}

msg_t::msg_t(const amqp_message_t& msg)
  : body_(msg.body), prop_(msg.properties)
{
}

msg_t::body_t msg_t::get_body() const
{
    return body_;
}

void msg_t::set_body(const body_t& body)
{
    body_ = body;
}

msg_t::prop_t msg_t::get_prop() const
{
    return prop_;
}

void msg_t::set_prop(const prop_t* const prop)
{
    prop_ = prop_t(prop);
}
