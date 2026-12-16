/*
 * Unit tests for zmq channel send/receive.
 */

#include <zmq/channel_t.h>

#include <catch.hpp>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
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

    // 记下收到的每一帧（PULL / SUB 两种角色通用）
    class recording_channel_t final : public channel_t
    {
        public:
            recording_channel_t(const std::string& addr, mode_t mode, bool is_svr)
              : channel_t(addr, mode, is_svr)
            {
            }

            void on_recv(const msg_t& msg, const void* buf, size_t len) override
            {
                std::lock_guard<std::mutex> lock(mutex_);
                frames_.emplace_back(msg, std::string(static_cast<const char*>(buf), len));
                cv_.notify_all();
            }

            bool wait_for(msg_t msg, std::chrono::milliseconds timeout)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                return cv_.wait_for(lock, timeout, [&]
                {
                    for (const auto& frame : frames_)
                    {
                        if (frame.first == msg) return true;
                    }
                    return false;
                });
            }

            std::vector<std::pair<msg_t, std::string>> frames()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return frames_;
            }

        private:
            std::mutex mutex_;
            std::condition_variable cv_;
            std::vector<std::pair<msg_t, std::string>> frames_;
    };

    std::string local_addr(int offset)
    {
        return "tcp://127.0.0.1:" + std::to_string(18000 + offset * 1000 + (getpid() % 1000));
    }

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

TEST_CASE("zmq channel drops a frame shorter than the message header", "[zmq][middleware]")
{
    const std::string addr = local_addr(1);
    recording_channel_t puller(addr, channel_t::PULLER, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    channel_t pusher(addr, channel_t::PUSHER, false);

    // 比帧头还短的 2 字节裸帧：不能按 size - 4 算长度（会下溢、越界读），丢掉它，后面的消息照常收到
    const char junk[2] = {'x', 'y'};
    pusher.send(junk, sizeof(junk));
    const std::string body = "rb1905";
    pusher.send(msg_t::SUBSCRIBE_REQ, body.data(), body.size());

    REQUIRE(puller.wait_for(msg_t::SUBSCRIBE_REQ, std::chrono::seconds(2)));
    const auto frames = puller.frames();
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].second == body);
}

TEST_CASE("zmq subscriber filter passes only the subscribed message type", "[zmq][middleware]")
{
    const std::string addr = local_addr(2);
    channel_t publisher(addr, channel_t::PUBLISHER, true);
    recording_channel_t subscriber(addr, channel_t::SUBSCRIBER, false);
    subscriber.filter(msg_t::MARKET_DATA);

    // PUB/SUB 连接建立前发的消息会丢（slow joiner），反复发到订阅端收到为止
    const std::string tick = "tick";
    const std::string rsp = "rsp";
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool received = false;
    while (!received && std::chrono::steady_clock::now() < deadline)
    {
        publisher.send(msg_t::SUBSCRIBE_RSP, rsp.data(), rsp.size());
        publisher.send(msg_t::MARKET_DATA, tick.data(), tick.size());
        received = subscriber.wait_for(msg_t::MARKET_DATA, std::chrono::milliseconds(20));
    }

    REQUIRE(received);
    for (const auto& frame : subscriber.frames())
    {
        REQUIRE(frame.first == msg_t::MARKET_DATA);
        REQUIRE(frame.second == tick);
    }
}
