/*
 * Unit tests for zmq channel send/receive.
 */

#include <zmq/channel_t.h>

#include <catch.hpp>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>

using namespace zmq;

namespace
{
    class capture_puller_t final : public channel_t
    {
        public:
            explicit capture_puller_t(const std::string& addr)
                : channel_t(addr, PULLER, true)
            {
            }

            void on_recv(const msg_t& msg, const void* buf, size_t len) override
            {
                std::lock_guard<std::mutex> lock(mutex_);
                last_msg = msg;
                last_body.assign(static_cast<const char*>(buf), len);
                received = true;
                cv_.notify_one();
            }

            bool wait_for_recv(std::chrono::milliseconds timeout = std::chrono::seconds(2))
            {
                std::unique_lock<std::mutex> lock(mutex_);
                return cv_.wait_for(lock, timeout, [this] { return received; });
            }

            msg_t last_msg{msg_t::INVALID};
            std::string last_body;

        private:
            std::mutex mutex_;
            std::condition_variable cv_;
            bool received{false};
    };

} // namespace

TEST_CASE("zmq channel send delivers framed tcp message", "[zmq][middleware]")
{
    const std::string addr = "tcp://127.0.0.1:" + std::to_string(18000 + (getpid() % 1000));
    capture_puller_t puller(addr);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    channel_t pusher(addr, channel_t::PUSHER, false);

    const std::string body = "rb1905";
    pusher.send(msg_t::SUBSCRIBE_REQ, body.data(), body.size());

    REQUIRE(puller.wait_for_recv());
    REQUIRE(puller.last_msg == msg_t::SUBSCRIBE_REQ);
    REQUIRE(puller.last_body == body);
}
