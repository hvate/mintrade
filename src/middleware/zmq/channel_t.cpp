/*
 * 2026 Hvate
 * All rights reserved.
 *
 * channel_t 实现 — libzmq 套接字生命周期、SUB 前缀过滤与多帧收发。
 */

#include "die.h"
#include "channel_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/endian_t.h"

#include <zmq.h>
#include <vector>
#include <chrono>
#include <thread>
#include <cerrno>
#include <cstring>
#include <cassert>

using namespace zmq;
using ploutus::endian::native_to_little_inplace;
using ploutus::endian::little_to_native_inplace;

static inline int _mode2zmq(channel_t::mode_t mode)
{
    switch(mode)
    {
        case channel_t::PUSHER:
            return ZMQ_PUSH;
        case channel_t::PULLER:
            return ZMQ_PULL;
        case channel_t::PUBLISHER:
            return ZMQ_PUB;
        case channel_t::SUBSCRIBER:
            return ZMQ_SUB;
        default:
            PLOUTUS_UNREACHABLE("zmq::channel_t: unknown mode {}", static_cast<int>(mode));
    };
}

channel_t::channel_t(const std::string& addr, mode_t mode, bool is_svr)
  : channel_t(addr, _mode2zmq(mode), is_svr)
{
}

static inline bool _is_recv(int type)
{
    return type == ZMQ_PULL || type == ZMQ_SUB;
}

static const size_t BUF_SIZE = UINT16_MAX;

channel_t::channel_t(const std::string& addr, int type, bool is_svr)
  : ctx_(die_on_nullptr(zmq_ctx_new(), "zmq_ctx_new")),
    sock_(die_on_nullptr(zmq_socket(ctx_, type), "zmq_socket")),
    buf_(_is_recv(type) ? new uint8_t[BUF_SIZE] : nullptr),
    thread_(_is_recv(type) ? new std::thread(&channel_t::do_thread, this) : nullptr)
{
    if (is_svr)
    {
        assert(type != ZMQ_SUB);
        die_on_error(zmq_bind(sock_, addr.c_str()), "server construct");
    }
    else
    {
        assert(type != ZMQ_PUB);
        die_on_error(zmq_connect(sock_, addr.c_str()), "client construct");
    }
}

channel_t::~channel_t()
{
    term();
    if (sock_) zmq_close(sock_);
}

void channel_t::term()
{
    if (thread_)
    {
        zmq_ctx_term(ctx_);
        thread_->join();
        thread_.reset();
    }
}

namespace
{
    // 帧头：msg_t 的取值按 uint32 小端编码，固定 4 字节（与 msg_t 枚举的底层类型无关）
    using frame_head_t = uint32_t;
    constexpr size_t k_head_size = sizeof(frame_head_t);

    frame_head_t encode_head(const msg_t& msg)
    {
        auto head = static_cast<frame_head_t>(msg);
        native_to_little_inplace(head);
        return head;
    }
}

void channel_t::send(const msg_t& msg, const void* buf, size_t len, bool more)
{
    const frame_head_t head = encode_head(msg);
    send(&head, k_head_size, true);
    send(buf, len, more);
}

// 发送单帧；EAGAIN（HWM/非阻塞）重试一次，仍失败则 LOGW 并丢弃；其它错误 LOGE，不 exit。
static bool _send_frame(void* sock, const void* buf, size_t len, int flags)
{
    int res = zmq_send(sock, buf, len, flags);
    if (res >= 0) return true;

    int err = zmq_errno();
    if (err == EAGAIN)
    {
        std::this_thread::sleep_for(std::chrono::microseconds(500));
        res = zmq_send(sock, buf, len, flags);
        if (res >= 0) return true;

        err = zmq_errno();
        PLOUTUS_LOGW("[channel] zmq::channel_t::send: message dropped (EAGAIN/HWM, len={} more={}): {}",
                     len, (flags & ZMQ_SNDMORE) != 0, zmq_strerror(err));
        return false;
    }

    PLOUTUS_LOGE("[channel] zmq::channel_t::send failed (len={} more={}): {}",
                 len, (flags & ZMQ_SNDMORE) != 0, zmq_strerror(err));
    return false;
}

void channel_t::send(const void* buf, size_t len, bool more)
{
    _send_frame(sock_, buf, len, more ? ZMQ_SNDMORE : 0);
}

void channel_t::on_recv(const msg_t&, const void*, size_t)
{
    PLOUTUS_UNREACHABLE("zmq::channel_t::on_recv: override in subclass");
}

// 构造 SUBSCRIBE/UNSUBSCRIBE 前缀：4 字节小端帧头 + 可选 body 前缀。
static inline void _construct_filvec(std::vector<uint8_t>& filvec, const msg_t& msg, const void* buf, size_t len)
{
    const frame_head_t head = encode_head(msg);
    filvec.resize(k_head_size + len);
    memcpy(filvec.data(), &head, k_head_size);
    if (len > 0) memcpy(filvec.data() + k_head_size, buf, len);
}

void channel_t::filter(const msg_t& msg, const void* buf, size_t len)
{
    std::vector<uint8_t> filvec;
    _construct_filvec(filvec, msg, buf, len);
    die_on_error(zmq_setsockopt(sock_, ZMQ_SUBSCRIBE, &filvec[0], filvec.size()), "filter()");
}

void channel_t::unfilter(const msg_t& msg, const void* buf, size_t len)
{
    std::vector<uint8_t> filvec;
    _construct_filvec(filvec, msg, buf, len);
    die_on_error(zmq_setsockopt(sock_, ZMQ_UNSUBSCRIBE, &filvec[0], filvec.size()), "unfilter()");
}

// 循环 zmq_recv 直至 ZMQ_RCVMORE==0，拼成完整多帧消息；res<=0 表示对端关闭或 ctx term。
int channel_t::do_recv()
{
    int size = 0;
    int more = 0;
    auto more_size = sizeof(more);

    do
    {
        int avail = static_cast<int>(BUF_SIZE) - size - 1;
        if (avail <= 0)
        {
            PLOUTUS_LOGE("[channel] zmq::channel_t::do_recv: buffer overflow, size={} BUF_SIZE={}", size, BUF_SIZE);
            return -1;
        }

        int res = zmq_recv(sock_, &buf_[size], avail, 0);
        if (res <= 0) return res;
        size += res;
        die_on_error(zmq_getsockopt(sock_, ZMQ_RCVMORE, &more, &more_size), "check more rcv");
    } while (more);
    return size;
}

void channel_t::do_thread()
{
    auto size = do_recv();
    while(size > 0)
    {
        if (static_cast<size_t>(size) < k_head_size)
        {
            // 不足一个帧头：对端不是本协议，丢弃（否则 size - 帧头 会下溢成超大长度）
            PLOUTUS_LOGW("[channel] zmq::channel_t::do_thread: frame shorter than header dropped, size={}", size);
            size = do_recv();
            continue;
        }

        frame_head_t head;
        memcpy(&head, buf_.get(), k_head_size);
        little_to_native_inplace(head);
        on_recv(static_cast<msg_t>(head), &buf_[k_head_size], static_cast<size_t>(size) - k_head_size);
        size = do_recv();
    }

    zmq_close(sock_);
    sock_ = nullptr;
}
