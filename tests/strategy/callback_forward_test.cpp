/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_trader_t / callback_pricer_t 把柜台连接状态（TD_SESSION）序列化后交给 Python 回调，
 * Python 侧按 0x1012 解析成 td_session_t（见 src/python/scripts/callback.py、prc.py）。
 */

#include "ploutus/tools/callback_pricer_t.h"
#include "ploutus/tools/callback_trader_t.h"
#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <catch.hpp>

using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::td_session_t;
using ploutus::pricer::callback_pricer_t;
using ploutus::pricer::callback_trader_t;

namespace
{
    struct forwarded_t
    {
        uint32_t type = 0;
        std::string data;
    };

    std::vector<forwarded_t> g_forwarded;

    void capture(uint32_t type, const char* data, size_t size)
    {
        g_forwarded.push_back(forwarded_t{ type, std::string(data, size) });
    }

    class null_sender_t final : public sender_i
    {
        public:
            void send(msg_t&, std::shared_ptr<receptor_i>) override
            {
            }
    };

    td_session_t parse_session(const forwarded_t& forwarded)
    {
        td_session_t session;
        REQUIRE(session.ParseFromString(forwarded.data));
        return session;
    }

    void deliver_session(receptor_i& receptor)
    {
        td_session_t session;
        session.set_state(td_session_t::DISCONNECTED);
        session.set_code(4097);
        session.set_message("front disconnected");
        msg_t msg{ msg_t::TD_SESSION, &session };
        receptor.recv(msg);
    }

} // namespace

TEST_CASE("callback_trader_t forwards TD_SESSION to the python callback", "[callback][td_session]")
{
    g_forwarded.clear();
    auto trader = std::make_shared<callback_trader_t>(std::make_shared<null_sender_t>(), &capture);
    deliver_session(*trader);

    REQUIRE(g_forwarded.size() == 1);
    CHECK(g_forwarded[0].type == msg_t::TD_SESSION);
    const auto session = parse_session(g_forwarded[0]);
    CHECK(session.state() == td_session_t::DISCONNECTED);
    CHECK(session.code() == 4097);
    CHECK(session.message() == "front disconnected");
}

TEST_CASE("callback_pricer_t forwards TD_SESSION to the python callback", "[callback][td_session]")
{
    g_forwarded.clear();
    auto pricer = std::make_shared<callback_pricer_t>(std::make_shared<null_sender_t>(), std::make_shared<null_sender_t>(), &capture);
    deliver_session(*pricer);

    REQUIRE(g_forwarded.size() == 1);
    CHECK(g_forwarded[0].type == msg_t::TD_SESSION);
    CHECK(parse_session(g_forwarded[0]).state() == td_session_t::DISCONNECTED);
}
