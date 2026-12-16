/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_signal_single_factor — 只订阅 signals.conf 里的一个因子（Ss 最小输出）。
 *
 * MdReplayer -> signal_server_t；对单个因子名发远程 SUB_SIG。
 * 适合在 demo_signal_factor_print（全部因子）或本地 SUB_SIG 之前先跑。
 * 换因子：PLOUTUS_SIGNAL_NAME=rb_bv_DIFF_LINEAR_SHIFT_1s
 */

#include "demo_common.hpp"

#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/utils/signal_parser_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>

#include <protobuf/signal_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include <protobuf/subscription_t.pb.h>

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
    class single_factor_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<single_factor_receptor_t>
    {
        public:
            single_factor_receptor_t(std::shared_ptr<sender_i> ss, std::string signal_name)
              : ss_(std::move(ss)),
                signal_name_(std::move(signal_name))
            {
            }

            void subscribe(const std::shared_ptr<single_factor_receptor_t>& self)
            {
                subscription_signal_t sub_sig;
                sub_sig.mutable_subscription()->set_name(signal_name_);
                sub_sig.set_is_local(false);
                msg_t msg{msg_t::SUB_SIG, &sub_sig};
                ss_->send(msg, self);
                std::cout << "SUB_SIG (remote): " << signal_name_ << "\n";

                const auto port = signal_parser_t::get_port(signal_name_);
                subscription_t sub_sym;
                sub_sym.set_name(port);
                sub_sym.set_is_local(false);
                msg_t sym_msg{msg_t::SUB_SYM, &sub_sym};
                ss_->send(sym_msg, self);
                std::cout << "SUB_SYM (remote): " << port << "\n";
            }

            void recv(const msg_t& msg) override final
            {
                switch (msg.type)
                {
                    case msg_t::ACK_SIG:
                    {
                        const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                        std::cout << "ACK " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }

                    case msg_t::ACK_MKT:
                    {
                        const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                        std::cout << "ACK mkt " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }

                    case msg_t::PUB_SIG:
                    {
                        const auto& sig = *static_cast<const signal_t*>(msg.buf);
                        if (sig.name() != signal_name_) break;
                        ++pub_count_;
                        if (pub_count_ <= max_print_)
                        {
                            std::cout << pub_count_ << "\t" << sig.value()
                                      << "\t" << sig.contract()
                                      << "\t" << sig.time() << "\n";
                        }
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
            std::string signal_name_;
            std::size_t pub_count_{0};
            const std::size_t max_print_ =
                static_cast<std::size_t>(std::max(1L, std::atol(getenv_or("PLOUTUS_PRINT_MAX_ROWS", "15").c_str())));
    };

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: Signal Server single factor");

    const auto signal_name = getenv_or("PLOUTUS_SIGNAL_NAME", "rb_tv_TYPE_5s");
    const auto tick_file = tick_replay_file();

    std::cout << "signal name : " << signal_name << "\n";
    std::cout << "tick input  : " << tick_file << "\n";
    std::cout << "pipeline    : MdReplayer -> Ss -> one remote PUB_SIG\n";
    std::cout << "columns     : row\\tvalue\\tcontract\\ttime\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
        return 1;
    }

    load_signal_configs();

    if (!signal_parser_t::is_valid(signal_name))
    {
        std::cerr << "Invalid or unknown signal: " << signal_name << "\n"
                  << "Check signals.conf or run list_signals_conf.py\n";
        return 1;
    }

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto receptor = std::make_shared<single_factor_receptor_t>(ss, signal_name);
    receptor->subscribe(receptor);

    const size_t ticks = md->run(0);
    std::cout << "---\n";
    std::cout << "replay ticks : " << ticks << "\n";
    std::cout << "PUB_SIG rows : " << receptor->pub_count()
              << " (printed cap PLOUTUS_PRINT_MAX_ROWS)\n";
    return (ticks == 0 || receptor->pub_count() == 0) ? 1 : 0;
}
