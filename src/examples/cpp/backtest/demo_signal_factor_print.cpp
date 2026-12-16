/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_signal_factor_print — 单独跑 Ss：远程 SUB_SIG + SUB_SYM，打印 PUB_SIG 因子。
 *
 * MdReplayer -> signal_server_t（不接 Ts / 策略 / SignalDumper）
 * 配置与 dump_market_update.py 相同；演示 merger_t 批量 PUB_SIG 链路。
 */

#include "demo_common.hpp"

#include <ploutus/protobuf/msg_t.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/utils/signal_parser_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>

#include <protobuf/signal_t.pb.h>
#include <protobuf/subscription_t.pb.h>

#include <set>
#include <algorithm>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;
using ploutus::utils::signal_parser_t;
using ploutus::signal::signal_server_t;
using ploutus::exchange::md_replayer_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_signal_t;

namespace
{
    void print_signal_chain(const signal_t& root, std::size_t& pub_count, const std::size_t max_print)
    {
        const signal_t* cur = &root;
        while (cur != nullptr)
        {
            if (pub_count < max_print)
            {
                std::cout << "  [PUB_SIG] " << cur->name() << " value=" << cur->value()
                          << " contract=" << cur->contract()
                          << " time=" << cur->time() << "\n";
            }
            ++pub_count;
            if (!cur->has_more()) break;

            cur = &cur->more();
        }
    }

    class factor_print_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<factor_print_receptor_t>
    {
        public:
            explicit factor_print_receptor_t(std::shared_ptr<sender_i> ss)
              : ss_(std::move(ss))
            {
            }

            void subscribe_all(const std::shared_ptr<factor_print_receptor_t>& self)
            {
                std::set<std::string> ports;
                const auto names = signal_parser_t::get_all_signals();
                std::cout << "signals in conf: " << names.size() << "\n";

                for (const auto& name : names)
                {
                    if (!signal_parser_t::is_valid(name))
                    {
                        std::cout << "  skip invalid: " << name << "\n";
                        continue;
                    }

                    ports.insert(signal_parser_t::get_port(name));
                    if (signal_parser_t::has_dep(name)) ports.insert(signal_parser_t::get_dep(name));

                    subscription_signal_t sub_sig;
                    sub_sig.mutable_subscription()->set_name(name);
                    sub_sig.set_is_local(false);
                    msg_t msg{msg_t::SUB_SIG, &sub_sig};
                    ss_->send(msg, self);
                    std::cout << "  SUB_SIG (remote): " << name << "\n";
                }

                for (const auto& port : ports)
                {
                    subscription_t sub_sym;
                    sub_sym.set_name(port);
                    sub_sym.set_is_local(false);
                    msg_t msg{msg_t::SUB_SYM, &sub_sym};
                    ss_->send(msg, self);
                    std::cout << "  SUB_SYM (remote): " << port << "\n";
                }
            }

            void recv(const msg_t& msg) override final
            {
                switch (msg.type)
                {
                    case msg_t::ACK_SIG:
                    {
                        const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                        std::cout << "[ACK_SIG] " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }
                    case msg_t::ACK_MKT:
                    {
                        const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                        std::cout << "[ACK_MKT] " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }
                    case msg_t::PUB_SIG:
                    {
                        const auto& root = *static_cast<const signal_t*>(msg.buf);
                        print_signal_chain(root, pub_count_, max_print_);
                        break;
                    }
                    default:
                        break;
                }
            }

            std::size_t pub_count() const
            {
                return pub_count_;
            }

        private:
            std::shared_ptr<sender_i> ss_;
            std::size_t pub_count_{0};
            const std::size_t max_print_ =
                static_cast<std::size_t>(std::max(1L, std::atol(getenv_or("PLOUTUS_PRINT_MAX_ROWS", "30").c_str())));
    };

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: Signal Server factor print");

    const auto tick_file = tick_replay_file();
    std::cout << "tick input  : " << tick_file << "\n";
    std::cout << "pipeline    : MdReplayer -> Ss (remote SUB_SIG) -> stdout\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
        return 1;
    }

    load_signal_configs();

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto receptor = std::make_shared<factor_print_receptor_t>(ss);
    receptor->subscribe_all(receptor);

    const size_t ticks = md->run(0);
    std::cout << "---\n";
    std::cout << "replay ticks : " << ticks << "\n";
    std::cout << "PUB_SIG rows : " << receptor->pub_count()
              << " (cap per chain via PLOUTUS_PRINT_MAX_ROWS)\n";
    return ticks == 0 ? 1 : 0;
}
