/*
 * Unit tests for AMQP msg_t.
 */

#include <amqp/msg_t.h>

#include <catch.hpp>
#include <cstring>

using namespace amqp;

TEST_CASE("amqp msg_t body round-trip", "[amqp][middleware]")
{
    const std::string payload = "rb1905";
    msg_t::body_t body(payload.c_str(), payload.size());

    const void* content = nullptr;
    size_t len = 0;
    body.get(content, len);
    REQUIRE(content != nullptr);
    REQUIRE(len == payload.size());
    REQUIRE(std::string(static_cast<const char*>(content), len) == payload);

    amqp_bytes_t bytes = body.to_amqp();
    REQUIRE(bytes.len == payload.size());
    REQUIRE(std::memcmp(bytes.bytes, payload.data(), payload.size()) == 0);

    const char* updated = "rb2001";
    body.set(updated, std::strlen(updated));
    body.get(content, len);
    REQUIRE(len == std::strlen(updated));
    REQUIRE(std::string(static_cast<const char*>(content), len) == updated);
}

TEST_CASE("amqp msg_t body from amqp_bytes_t", "[amqp][middleware]")
{
    const std::string payload = "instrument";
    amqp_bytes_t raw = { payload.size(), const_cast<char*>(payload.data()) };
    msg_t::body_t body(raw);

    const void* content = nullptr;
    size_t len = 0;
    body.get(content, len);
    REQUIRE(len == payload.size());
    REQUIRE(std::string(static_cast<const char*>(content), len) == payload);
}

TEST_CASE("amqp msg_t prop persistent delivery mode", "[amqp][middleware]")
{
    msg_t::prop_t prop;
    REQUIRE(prop.to_amqp() == nullptr);

    bool enabled = false;
    bool value = false;
    prop.get(msg_t::prop_t::PERSISTENT, enabled, value);
    REQUIRE_FALSE(enabled);

    prop.set(msg_t::prop_t::PERSISTENT, true, true);
    const amqp_basic_properties_t* amqp_prop = prop.to_amqp();
    REQUIRE(amqp_prop != nullptr);
    REQUIRE((amqp_prop->_flags & AMQP_BASIC_DELIVERY_MODE_FLAG) != 0);
    REQUIRE(amqp_prop->delivery_mode == 2);

    prop.get(msg_t::prop_t::PERSISTENT, enabled, value);
    REQUIRE(enabled);
    REQUIRE(value);

    prop.set(msg_t::prop_t::PERSISTENT, true, false);
    prop.get(msg_t::prop_t::PERSISTENT, enabled, value);
    REQUIRE(enabled);
    REQUIRE_FALSE(value);
    REQUIRE(prop.to_amqp()->delivery_mode == 1);
}

TEST_CASE("amqp msg_t prop copy and message envelope", "[amqp][middleware]")
{
    msg_t::prop_t persistent;
    persistent.set(msg_t::prop_t::PERSISTENT, true, true);

    const std::string payload = "tick";
    msg_t message(msg_t::body_t(payload.c_str(), payload.size()), &persistent);

    const void* content = nullptr;
    size_t len = 0;
    message.get_body().get(content, len);
    REQUIRE(std::string(static_cast<const char*>(content), len) == payload);
    REQUIRE(message.get_prop().to_amqp() != nullptr);

    amqp_message_t envelope{};
    envelope.body = message.get_body().to_amqp();
    envelope.properties = *message.get_prop().to_amqp();

    msg_t decoded(envelope);
    decoded.get_body().get(content, len);
    REQUIRE(std::string(static_cast<const char*>(content), len) == payload);

    bool enabled = false;
    bool value = false;
    decoded.get_prop().get(msg_t::prop_t::PERSISTENT, enabled, value);
    REQUIRE(enabled);
    REQUIRE(value);
}

TEST_CASE("amqp msg_t subscription body encoding", "[amqp][middleware]")
{
    const std::string instr = "IF2506";
    msg_t subscription(msg_t::body_t(instr.c_str(), instr.length()));

    const void* content = nullptr;
    size_t len = 0;
    subscription.get_body().get(content, len);
    REQUIRE(len == instr.length());
    REQUIRE(std::string(static_cast<const char*>(content), len) == instr);
}
