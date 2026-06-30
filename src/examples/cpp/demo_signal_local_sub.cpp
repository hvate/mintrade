/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — local SUB_SIG: cacher_t + pinger_t empty PUB_SIG pulse.
 *
 * MdReplayer -> signal_server_t (no Ts / Strategy / SignalDumper)
 * is_local=true on SUB_SIG / SUB_SYM; factor values live in local signal::signal_t
 * (delivered via ACK_SIG pointer). PUB_SIG with buf=nullptr is the batch-end sync pulse.
 * Contrast with demo_signal_factor_print (remote merger_t protobuf chain).
 */

#include "demo_common.hpp"

#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/signal/market_data_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/signal/signal_t.h>
#include <ploutus/utils/signal_parser_t.h>

#include <ploutus/protobuf/msg_t.h>
#include <protobuf/subscription_t.pb.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::subscription_t;
using ploutus::signal::signal_server_t;
using ploutus::signal::market_data_t;
using ploutus::signal::signal_t;
using ploutus::utils::signal_parser_t;

namespace
{
    class local_sub_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<local_sub_receptor_t>
    {
        public:
            explicit local_sub_receptor_t(std::shared_ptr<sender_i> ss)
                : ss_(std::move(ss))
            {
            }

            void subscribe_all(const std::shared_ptr<local_sub_receptor_t> & self)
            {
                std::set<std::string> ports;
                const auto names = signal_parser_t::get_all_signals();
                std::cout << "signals in conf: " << names.size() << " (local SUB_SIG)\n";

                for (const auto & name : names)
                {
                    if (!signal_parser_t::is_valid(name))
                    {
                        std::cout << "  skip invalid: " << name << "\n";
                        continue;
                    }

                    ports.insert(signal_parser_t::get_port(name));

                    subscription_signal_t sub_sig;
                    sub_sig.mutable_subscription()->set_name(name);
                    sub_sig.set_is_local(true);
                    msg_t msg{msg_t::SUB_SIG, &sub_sig};
                    ss_->send(msg, self);
                    std::cout << "  SUB_SIG (local): " << name << "\n";
                }

                for (const auto & port : ports)
                {
                    subscription_t sub_sym;
                    sub_sym.set_name(port);
                    sub_sym.set_is_local(true);
                    msg_t msg{msg_t::SUB_SYM, &sub_sym};
                    ss_->send(msg, self);
                    std::cout << "  SUB_SYM (local): " << port << "\n";
                }
            }

            void recv(const msg_t & msg) override final
            {
                switch (msg.type)
                {
                    case msg_t::ACK_SIG:
                    {
                        const auto & ack = *static_cast<const signal_t *>(msg.buf);
                        caches_[ack.name] = &ack;
                        std::cout << "[ACK_SIG local] " << ack.name
                                  << " accept=" << (ack.is_accept ? "yes" : "no")
                                  << " (cache ptr registered)\n";
                        break;
                    }
                    case msg_t::ACK_MKT:
                    {
                        const auto & md = *static_cast<const market_data_t *>(msg.buf);
                        std::cout << "[ACK_MKT local] " << md.contract
                                  << " accept=" << (md.is_accept ? "yes" : "no") << "\n";
                        break;
                    }
                    case msg_t::PUB_SIG:
                    {
                        if (msg.buf != nullptr)
                        {
                            std::cout << "[PUB_SIG] unexpected non-null buf in local mode\n";
                            break;
                        }
                        ++pulse_count_;
                        if (pulse_count_ > max_print_)
                        {
                            break;
                        }
                        std::cout << "  [PUB_SIG pulse] tick batch #" << pulse_count_ << ":\n";
                        for (const auto & entry : caches_)
                        {
                            const signal_t * sig = entry.second;
                            if (sig == nullptr || std::isnan(sig->value.load()))
                            {
                                continue;
                            }

                            std::cout << "    " << sig->name << " value=" << sig->value.load()
                                      << " contract=" << sig->contract
                                      << " time=" << sig->time.load() << "\n";
                        }
                        break;
                    }
                    case msg_t::PUB_MKT:
                    {
                        if (msg.buf == nullptr)
                        {
                            break;
                        }
                        break;
                    }
                    default:
                        break;
                }
            }

            std::size_t pulse_count() const
            {
                return pulse_count_;
            }

        private:
            std::shared_ptr<sender_i> ss_;
            std::map<std::string, const signal_t *> caches_;
            std::size_t pulse_count_{0};
            const std::size_t max_print_ =
                static_cast<std::size_t>(std::max(1L, std::atol(getenv_or("PLOUTUS_PRINT_MAX_ROWS", "20").c_str())));
    };

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: Signal Server local SUB_SIG");

    const auto tick_file = tick_replay_file();
    std::cout << "tick input  : " << tick_file << "\n";
    std::cout << "pipeline    : MdReplayer -> Ss (local SUB_SIG + pinger pulse) -> stdout\n";
    std::cout << "note        : remote chain demo is demo_signal_factor_print\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py\n";
        return 1;
    }

    load_signal_configs();

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto receptor = std::make_shared<local_sub_receptor_t>(ss);
    receptor->subscribe_all(receptor);

    const size_t ticks = md->run(0);
    std::cout << "---\n";
    std::cout << "replay ticks   : " << ticks << "\n";
    std::cout << "pinger pulses  : " << receptor->pulse_count()
              << " (cap via PLOUTUS_PRINT_MAX_ROWS)\n";
    std::cout << "read values from local signal_t after each null PUB_SIG pulse\n";
    return ticks == 0 ? 1 : 0;
}
