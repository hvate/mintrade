/*
 * 2026 Hvate
 * All rights reserved.
 *
 * channel_t 实现 — 连接、发布、匿名队列多路由消费。
 */

#include "utils.h"
#include "channel_t.h"
#include <string.h>
#include <rabbitmq-c/tcp_socket.h>

using namespace amqp;

channel_t::consumer_i::~consumer_i()
{
}

const char* const channel_t::AMQ_DIRECT = "amq.direct";
const char* const channel_t::AMQ_TOPIC = "amq.topic";

/** 从 "host/vhost" 拆出 TCP 域名与 AMQP virtual host。 */
void _split(const std::string& host, std::string& domain, std::string& vt)
{
    auto pos = host.find('/');
    domain = host.substr(0, pos);
    vt = host.substr(pos == std::string::npos ? host.size() : (pos + 1));
    if (vt.empty())
    {
        vt = "/";
    }
}

channel_t::channel_t(const std::string& host, const int& port, const std::string& user, const std::string& password)
  : thread_running_(false)
{
    std::string vt;
    std::string domain;
    ::memset(&queue_name_, 0, sizeof(queue_name_));
    _split(host, domain, vt);
    conn_ = amqp_new_connection();
    auto socket = amqp_tcp_socket_new(conn_);
    if (!socket)
    {
        die("Creating TCP socket");
    }

    if (amqp_socket_open(socket, domain.c_str(), port))
    {
        die("Opening TCP socket");
    }

    die_on_amqp_error(amqp_login(conn_, vt.c_str(), 0, 131072, 0, AMQP_SASL_METHOD_PLAIN, user.c_str(), password.c_str()), "Logging in");
    amqp_channel_open(conn_, 1);
    die_on_amqp_error(amqp_get_rpc_reply(conn_), "Opening Channel");
}

void channel_t::produce(const char* exchange, const char* route, const msg_t& msg)
{
    std::unique_lock<std::mutex> lock(mutex_);
    die_on_error(
        amqp_basic_publish(
            conn_,
            1,
            amqp_cstring_bytes(exchange),
            amqp_cstring_bytes(route),
            0,
            0,
            msg.get_prop().to_amqp(),
            msg.get_body().to_amqp()),
        "Publishing");
}

void channel_t::add_consumer(const char* exchange, const char* route, std::shared_ptr<consumer_i> consumer)
{
    std::unique_lock<std::mutex> lock(waiting_consumers_mutex_);
    auto key = std::make_pair(exchange, route);
    waiting_consumers_[key] = consumer;
    if (!thread_running_)
    {
        thread_running_ = true;
        thread_.reset(new std::thread(&channel_t::do_thread, this));
    }
}

void channel_t::do_add_consumer(const exchange_route_t& key, std::shared_ptr<consumer_i> consumer)
{
    bool exist = (consumers_.find(key) != consumers_.end());
    consumers_[key] = consumer;
    if (exist)
    {
        return;
    }

    if (!queue_name_.bytes)
    {
        auto r = amqp_queue_declare(conn_, 1, amqp_empty_bytes, 0, 0, 0, 1, amqp_empty_table);
        die_on_amqp_error(amqp_get_rpc_reply(conn_), "Declaring queue");
        queue_name_ = amqp_bytes_malloc_dup(r->queue);
        if (queue_name_.bytes == nullptr)
        {
            throw std::bad_alloc();
        }
    }

    amqp_queue_bind(conn_, 1, queue_name_, amqp_cstring_bytes(key.first.c_str()), amqp_cstring_bytes(key.second.c_str()), amqp_empty_table);
    die_on_amqp_error(amqp_get_rpc_reply(conn_), "Binding queue");
    amqp_basic_consume(conn_, 1, queue_name_, amqp_empty_bytes, 0, 1, 0, amqp_empty_table);
    die_on_amqp_error(amqp_get_rpc_reply(conn_), "Adding consumer");
}

void channel_t::do_thread()
{
    while (thread_running_)
    {
        consumers_t consumers;
        {
            std::unique_lock<std::mutex> lock(waiting_consumers_mutex_);
            consumers.swap(waiting_consumers_);
        }

        for (auto& key_consumer : consumers)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            do_add_consumer(key_consumer.first, key_consumer.second);
        }

        {
            std::unique_lock<std::mutex> lock(mutex_);
            amqp_maybe_release_buffers(conn_);
            amqp_envelope_t envelope;
            timeval tv = { 0, 100000 };  // 100ms 超时，便于处理新 add_consumer 与优雅退出
            if (AMQP_RESPONSE_NORMAL != amqp_consume_message(conn_, &envelope, &tv, 0).reply_type)
            {
                continue;
            }

            auto key = std::make_pair(std::string(static_cast<char *>(envelope.exchange.bytes), envelope.exchange.len), std::string(static_cast<char *>(envelope.routing_key.bytes), envelope.routing_key.len));
            auto it = consumers_.find(key);
            if (it != consumers_.end())
            {
                (*it).second->consume(msg_t(envelope.message));
            }

            amqp_destroy_envelope(&envelope);
        }
    }
}

channel_t::~channel_t()
{
    if (thread_)
    {
        thread_running_ = false;
        thread_->join();
    }

    if (queue_name_.bytes)
    {
        amqp_bytes_free(queue_name_);
    }

    die_on_amqp_error(amqp_channel_close(conn_, 1, AMQP_REPLY_SUCCESS), "Closing channel");
    die_on_amqp_error(amqp_connection_close(conn_, AMQP_REPLY_SUCCESS), "Closing connection");
    die_on_error(amqp_destroy_connection(conn_), "Ending connection");
}
