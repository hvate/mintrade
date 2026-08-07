/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — tick replay -> time bars (OHLCV) + Signal Server factors.
 *
 * MdReplayer -> SUB_SYM -> PUB_MKT drives update_bar_data() K-lines;
 * MdReplayer -> Ss -> PUB_SIG prints rb_tv / rb_bv style factors from signals.conf.
 * No live CTP; same replay sample as demo_historical_tick_replay.
 */

#include "demo_common.hpp"

#include <ploutus/time/utils.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/signal/market_data_t.h>
#include <ploutus/pricer/strategy/utils.h>
#include <ploutus/utils/signal_parser_t.h>
#include <ploutus/utils/symbol_parser_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/exchange/md_replayer_t.h>

#include <protobuf/signal_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <vector>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::pricer::strategy::bar_t;
using ploutus::pricer::strategy::update_bar_data;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::subscription_t;
using ploutus::signal::signal_server_t;
using pb_market_data_t = ploutus::protobuf::market_data_t;
using signal_md_t = ploutus::signal::market_data_t;
using ploutus::time::nano_to_string;
using ploutus::time::str2nano;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;

namespace
{
    void copy_proto_to_signal_md(const pb_market_data_t & src, signal_md_t & dst)
    {
        dst.contract = src.contract();
        dst.timestamps.exchange = src.has_timestamps() ? src.timestamps().exchange() : 0ULL;
        dst.timestamps.dataserver = src.has_timestamps() ? src.timestamps().dataserver() : 0ULL;
        dst.lastprice = src.lastprice();
        dst.volume = src.volume();
        dst.turnover = src.turnover();
        dst.openinterest = src.openinterest();
        if (src.bid_size() > 0)
        {
            dst.bid[0].price = src.bid(0).price();
            dst.bid[0].volume = src.bid(0).volume();
        }

        if (src.ask_size() > 0)
        {
            dst.ask[0].price = src.ask(0).price();
            dst.ask[0].volume = src.ask(0).volume();
        }
    }

    void print_bar_row(const std::size_t index, const bar_t & bar)
    {
        const uint64_t bar_vol = (bar.evolume >= bar.svolume) ? (bar.evolume - bar.svolume) : 0ULL;
        std::cout << "[BAR " << index << "] "
                  << nano_to_string(bar.stime) << " .. " << nano_to_string(bar.etime)
                  << "  O=" << std::fixed << std::setprecision(2) << bar.open_px
                  << "  H=" << bar.high_px
                  << "  L=" << bar.low_px
                  << "  C=" << bar.last_px
                  << "  V=" << bar_vol << "\n";
    }

    void print_signal_row(const std::size_t row, const signal_t & sig)
    {
        std::cout << "[FACTOR " << row << "] " << sig.name()
                  << "  value=" << std::fixed << std::setprecision(6) << sig.value()
                  << "  contract=" << sig.contract()
                  << "  time=" << sig.time() << "\n";
    }

    std::vector<std::string> default_factor_names()
    {
        return {"rb_tv_TYPE_5s", "rb_bv_DIFF_LINEAR_SHIFT_1s"};
    }

    class bar_factor_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<bar_factor_receptor_t>
    {
        public:
            bar_factor_receptor_t(std::shared_ptr<sender_i> ss,
                                  std::vector<std::string> factor_names,
                                  uint64_t bar_stime,
                                  uint64_t bar_size_sec)
                                    : ss_(std::move(ss)),
                                      factor_names_(std::move(factor_names)),
                                      bar_stime_(bar_stime),
                                      bar_size_sec_(bar_size_sec)
            {
            }

            void subscribe_all(const std::shared_ptr<bar_factor_receptor_t> & self)
            {
                const std::string port = "rb";
                if (!symbol_parser_t::has_contract(port))
                {
                    std::cerr << "symbol_list.conf missing port: " << port << "\n";
                    return;
                }

                contract_ = symbol_parser_t::get_contract(port);
                std::cout << "contract     : " << contract_ << " (port " << port << ")\n";
                std::cout << "bar interval : " << bar_size_sec_ << "s from "
                          << nano_to_string(bar_stime_) << "\n";
                std::cout << "factors      : ";
                for (std::size_t i = 0; i < factor_names_.size(); ++i)
                {
                    if (i > 0)
                    {
                        std::cout << ", ";
                    }
                    std::cout << factor_names_[i];
                }
                std::cout << "\n";

                for (const auto & name : factor_names_)
                {
                    if (!signal_parser_t::is_valid(name))
                    {
                        std::cout << "  skip invalid signal: " << name << "\n";
                        continue;
                    }
                    subscription_signal_t sub_sig;
                    sub_sig.mutable_subscription()->set_name(name);
                    sub_sig.set_is_local(false);
                    msg_t sig_msg{msg_t::SUB_SIG, &sub_sig};
                    ss_->send(sig_msg, self);
                    std::cout << "SUB_SIG      : " << name << "\n";
                }

                subscription_t sub_sym;
                sub_sym.set_name(port);
                sub_sym.set_is_local(false);
                msg_t sym_msg{msg_t::SUB_SYM, &sub_sym};
                ss_->send(sym_msg, self);
                std::cout << "SUB_SYM      : " << port << "\n";
            }

            void recv(const msg_t & msg) override final
            {
                switch (msg.type)
                {
                    case msg_t::ACK_MKT:
                    {
                        const auto & result = *static_cast<const subscription_result_t *>(msg.buf);
                        std::cout << "[ACK_MKT] " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }
                    case msg_t::ACK_SIG:
                    {
                        const auto & result = *static_cast<const subscription_result_t *>(msg.buf);
                        std::cout << "[ACK_SIG] " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }
                    case msg_t::PUB_MKT:
                    {
                        const auto & pb = *static_cast<const pb_market_data_t *>(msg.buf);
                        if (pb.contract() != contract_)
                        {
                            break;
                        }
                        ++tick_count_;
                        copy_proto_to_signal_md(pb, scratch_md_);
                        const bool new_bar = update_bar_data(
                            bars_, bar_stime_, bar_size_sec_, &scratch_md_);
                        if (new_bar && bars_.size() >= 2 && bars_printed_ < max_print_)
                        {
                            print_bar_row(bars_printed_, bars_[bars_.size() - 2]);
                            ++bars_printed_;
                        }
                        break;
                    }
                    case msg_t::PUB_SIG:
                    {
                        const auto & sig = *static_cast<const signal_t *>(msg.buf);
                        for (const auto & want : factor_names_)
                        {
                            if (sig.name() != want)
                            {
                                continue;
                            }
                            ++factor_pub_count_;
                            if (factors_printed_ < max_print_)
                            {
                                print_signal_row(factors_printed_, sig);
                                ++factors_printed_;
                            }
                            break;
                        }
                        break;
                    }
                    default:
                        break;
                }
            }

            std::size_t tick_count() const
            {
                return tick_count_;
            }

            std::size_t bars_closed() const
            {
                return bars_printed_;
            }

            std::size_t factor_pub_count() const
            {
                return factor_pub_count_;
            }

            void print_trailing_bar() const
            {
                if (bars_.empty() || bars_printed_ >= max_print_)
                {
                    return;
                }
                std::cout << "[BAR last] (incomplete)\n";
                print_bar_row(bars_printed_, bars_.back());
            }

        private:
            std::shared_ptr<sender_i> ss_;
            std::vector<std::string> factor_names_;
            uint64_t bar_stime_;
            uint64_t bar_size_sec_;
            std::string contract_;
            signal_md_t scratch_md_;
            std::vector<bar_t> bars_;
            std::size_t tick_count_{0};
            std::size_t bars_printed_{0};
            std::size_t factors_printed_{0};
            std::size_t factor_pub_count_{0};
            const std::size_t max_print_ =
                static_cast<std::size_t>(std::max(1L, std::atol(getenv_or("PLOUTUS_PRINT_MAX_ROWS", "20").c_str())));
    };

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: tick -> K-line bars + factors");

    const auto tick_file = tick_replay_file();
    const uint64_t bar_size_sec = static_cast<uint64_t>(std::max(
        1L, std::atol(getenv_or("PLOUTUS_BAR_SIZE_SEC", "60").c_str())));
    const uint64_t bar_stime = str2nano(getenv_or("PLOUTUS_BAR_SESSION_START", session_start()));

    std::cout << "tick input   : " << tick_file << "\n";
    std::cout << "pipeline     : MdReplayer -> bars (update_bar_data) + Ss -> PUB_SIG\n";
    std::cout << "columns      : [BAR] O/H/L/C/V  |  [FACTOR] name value contract time\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py\n";
        return 1;
    }

    load_signal_configs();

    const auto factor_names = default_factor_names();
    for (const auto & name : factor_names)
    {
        if (!signal_parser_t::is_valid(name))
        {
            std::cerr << "Unknown signal in signals.conf: " << name << "\n";
            return 1;
        }
    }

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto receptor = std::make_shared<bar_factor_receptor_t>(
        ss, factor_names, bar_stime, bar_size_sec);
    receptor->subscribe_all(receptor);

    const size_t ticks = md->run(0);
    receptor->print_trailing_bar();

    std::cout << "---\n";
    std::cout << "replay ticks     : " << ticks << "\n";
    std::cout << "ticks processed  : " << receptor->tick_count() << "\n";
    std::cout << "closed bars out  : " << receptor->bars_closed()
              << " (cap PLOUTUS_PRINT_MAX_ROWS)\n";
    std::cout << "factor updates   : " << receptor->factor_pub_count() << "\n";

    if (ticks == 0 || receptor->factor_pub_count() == 0)
    {
        return 1;
    }
    return 0;
}
