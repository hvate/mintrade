/*
 * 2026 Hvate
 * All rights reserved.
 *
 * 订阅者收到 ACK_MKT / ACK_SIG 时只记下 Ss 给的缓冲，不往里写：
 * 缓冲由 Ss 的行情 / 因子线程写，重复 ACK（如断线重订）时也不能把已有的时间戳清掉。
 * 覆盖 model_dumper_t、signal_dumper_t、regression_t。
 */

#include "config_fake.h"
#include "regression_fixture.h"
#include "strategy/td_fake.h"
#include "pricer/strategy/model_dumper_t.h"
#include "pricer/strategy/regression_t.h"
#include "pricer/strategy/signal_dumper_t.h"
#include "signal/signal_t.h"
#include "types/market_data_t.h"
#include "protobuf/msg_t.h"

#include <boost/filesystem.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <catch.hpp>

using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::pricer::strategy::model_dumper_t;
using ploutus::pricer::strategy::regression_t;
using ploutus::pricer::strategy::signal_dumper_t;
using ploutus::types::market_data_t;
using ploutus::types::market_data_update_t;

namespace
{
    // 测试不走订阅流程（不调 run()），Ss 收到什么都不回。
    class silent_ss_t final : public sender_i
    {
        public:
            void send(msg_t&, std::shared_ptr<receptor_i>) override {}
    };

    // 临时输出文件，析构时删除。
    struct temp_output_t
    {
        temp_output_t()
          : path(boost::filesystem::temp_directory_path()
                 / boost::filesystem::unique_path("subscriber_ack_test-%%%%-%%%%.dump"))
        {
        }

        ~temp_output_t()
        {
            boost::system::error_code ec;
            boost::filesystem::remove(path, ec);
        }

        boost::filesystem::path path;
    };

    // 已经收过行情的因子缓冲：时间非 0。
    void fill_signal(ploutus::signal::signal_t& signal, const std::string& name)
    {
        signal.name = name;
        signal.value = 1.5;
        signal.time = 987654321ULL;
        signal.local_time = 0;
        signal.is_accept = true;
    }

    // 重复两次 ACK_SIG（断线重订时 Ss 会再发一次）后因子缓冲原样不动。
    // 订阅者会留着这个指针，signal 要比 subscriber 活得久。
    void check_ack_sig_leaves_buffer(receptor_i& subscriber, ploutus::signal::signal_t& signal, const std::string& name)
    {
        fill_signal(signal, name);
        msg_t ack_sig = { msg_t::ACK_SIG, &signal };
        subscriber.recv(ack_sig);
        subscriber.recv(ack_sig);

        CHECK(signal.time.load() == 987654321ULL);
        CHECK(signal.value.load() == 1.5);
    }
}

TEST_CASE("model_dumper does not write into the buffers Ss hands it on ACK", "[subscriber_ack][model_dumper]")
{
    temp_output_t output;
    market_data_t md;
    ploutus::signal::signal_t signal;
    auto dumper = model_dumper_t::new_model_dumper(std::make_shared<silent_ss_t>(), output.path.string());

    md.contract = "rb1705";
    md.is_accept = true;
    {
        market_data_update_t update(md);
        md.timestamps.exchange = 1234567890ULL;
        md.lastprice = 3000.0;
    }
    const uint64_t seq_before = md.seq.load();

    msg_t ack_mkt = { msg_t::ACK_MKT, &md };
    dumper->recv(ack_mkt);
    dumper->recv(ack_mkt);

    CHECK(md.timestamps.exchange.load() == 1234567890ULL);
    CHECK(md.seq.load() == seq_before);

    check_ack_sig_leaves_buffer(*dumper, signal, "rb.signal");
}

TEST_CASE("signal_dumper does not write into the signal buffer Ss hands it on ACK", "[subscriber_ack][signal_dumper]")
{
    temp_output_t output;
    ploutus::signal::signal_t signal;
    auto dumper = signal_dumper_t::new_signal_dumper(std::make_shared<silent_ss_t>(), "09:00:00", "15:00:00", output.path.string());

    check_ack_sig_leaves_buffer(*dumper, signal, "rb.signal");
}

TEST_CASE("regression_t does not write into the signal buffer Ss hands it on ACK", "[subscriber_ack][regression]")
{
    fake::config_t::init_conf();
    ploutus::signal::signal_t signal;
    auto td = std::make_shared<strategy::fake::td_exchange_t>();
    auto ss = std::make_shared<regression_test::regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.smoke", "20161111", td, ss);
    REQUIRE(strategy != nullptr);

    check_ack_sig_leaves_buffer(*strategy, signal, "rb_bv_DIFF_LINEAR_SHIFT_1s");
}
