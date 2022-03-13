#include "stdafx.h"
#include "CppUnitTest.h"
#include <amqp/channel_t.h>
#include <thread>
#include <chrono>
#include <memory>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace std;
using namespace amqp;

namespace ut
{
	TEST_CLASS(amqp_chnl_test)
	{
	public:
        class consumer_t : public channel_t::consumer_i
        {
        public:
            virtual void consume(const msg_t & msg) override
            {
                const void * content = nullptr;
                size_t len = 0;
                msg.get_body().get(content, len);
                content_.reset(malloc(len), free);
                memcpy(content_.get(), content, len);
                len_ = len;
            }
            consumer_t() : len_(0)
            {
            }
            shared_ptr<void> content_;
            size_t len_;
        };
		TEST_METHOD(single_comm_test)
		{
            channel_t channel(
                "localhost",
                5672,
                "guest",
                "guest");
            shared_ptr<consumer_t> consumer(new consumer_t);
            const char * content = "dead beef";
            const char * exchange = "amq.direct";
            msg_t msg(msg_t::body_t(content, strlen(content)));
            channel.produce(exchange, "", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            channel.add_consumer(exchange, "", consumer);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            Assert::IsTrue(!consumer->content_.get());
            Assert::AreEqual(size_t(0), consumer->len_);
            channel.produce(exchange, "", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            Assert::IsTrue(memcmp(content, consumer->content_.get(), strlen(content)) == 0);
            Assert::AreEqual(strlen(content), consumer->len_);
        }
		TEST_METHOD(pair_comm_test)
		{
            channel_t produce_channel(
                "localhost",
                5672,
                "guest",
                "guest");
            channel_t consume_channel(
                "localhost",
                5672,
                "guest",
                "guest");
            shared_ptr<consumer_t> consumer(new consumer_t);
            const char * content = "dead beef";
            const char * exchange = "amq.direct";
            msg_t msg(msg_t::body_t(content, strlen(content)));
            produce_channel.produce(exchange, "", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            consume_channel.add_consumer(exchange, "", consumer);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            Assert::IsTrue(!consumer->content_.get());
            Assert::AreEqual(size_t(0), consumer->len_);
            produce_channel.produce(exchange, "", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            Assert::IsTrue(memcmp(content, consumer->content_.get(), strlen(content)) == 0);
            Assert::AreEqual(strlen(content), consumer->len_);
        }
		TEST_METHOD(vt_mult_queue_test)
		{
            channel_t produce_channel(
                "localhost/test",
                5672,
                "guest",
                "guest");
            channel_t consume_channel(
                "localhost/test",
                5672,
                "guest",
                "guest");
            shared_ptr<consumer_t> consumer1(new consumer_t);
            shared_ptr<consumer_t> consumer2(new consumer_t);
            const char * content = "dead beef";
            const char * exchange = "amq.topic";
            msg_t msg(msg_t::body_t(content, strlen(content)));
            produce_channel.produce(exchange, "", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            consume_channel.add_consumer(exchange, "test1", consumer1);
            consume_channel.add_consumer(exchange, "test2", consumer2);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            Assert::IsTrue(!consumer1->content_.get());
            Assert::IsTrue(!consumer2->content_.get());
            Assert::AreEqual(size_t(0), consumer1->len_);
            Assert::AreEqual(size_t(0), consumer2->len_);
            produce_channel.produce(exchange, "", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            Assert::IsTrue(!consumer1->content_.get());
            Assert::IsTrue(!consumer2->content_.get());
            Assert::AreEqual(size_t(0), consumer1->len_);
            Assert::AreEqual(size_t(0), consumer2->len_);
            produce_channel.produce(exchange, "test1", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            Assert::IsTrue(memcmp(content, consumer1->content_.get(), strlen(content)) == 0);
            Assert::IsTrue(!consumer2->content_.get());
            Assert::AreEqual(strlen(content), consumer1->len_);
            Assert::AreEqual(size_t(0), consumer2->len_);
            produce_channel.produce(exchange, "test2", msg);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            Assert::IsTrue(memcmp(content, consumer1->content_.get(), strlen(content)) == 0);
            Assert::IsTrue(memcmp(content, consumer2->content_.get(), strlen(content)) == 0);
            Assert::AreEqual(strlen(content), consumer1->len_);
            Assert::AreEqual(strlen(content), consumer2->len_);
        }
	};
}