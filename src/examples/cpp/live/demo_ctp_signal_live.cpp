/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_ctp_signal_live — CTP 实盘 Md → signal_server_t → PUB_SIG 写成文本日志。
 *
 * receptor / SUB_SIG 的用法同 demo_signal_single_factor，只是 Md 换成
 * ctp::md_exchange_t 而不是 MdReplayer。不接 Td、不跑策略、不下单。
 *
 * 编译：PLOUTUS_BUILD_CPP_EXAMPLES=ON、PLOUTUS_BUILD_CTP=ON。
 * CTP SDK：src/adapters/ctp/v6.3.15/lib/
 *
 * 配置：
 *   - JSON：export PLOUTUS_CTP_CONFIG=/path/to/ctp_config.json
 *   - 或环境变量：PLOUTUS_CTP_MD_IP、PLOUTUS_CTP_MD_BROKER、PLOUTUS_CTP_MD_USER、
 *     PLOUTUS_CTP_MD_PASSWORD
 *
 * 因子 / 输出：
 *   PLOUTUS_SIGNAL_NAME     — signals.conf 里的因子名（默认 rb_tv_TYPE_5s）
 *   PLOUTUS_SIGNAL_LOG      — 输出的文本文件（默认 signal_live.log）
 *   PLOUTUS_RUN_SECONDS     — 跑 N 秒后退出（默认 300；0 = 一直跑）
 *   PLOUTUS_PRINT_MAX_ROWS  — 前 N 行同时打到 stdout（默认 20）
 *
 * 运行：
 *   export PLOUTUS_CTP_CONFIG=/path/to/ctp_config.json
 *   bash scripts/run-ploutus.sh build/bin/demo_ctp_signal_live
 */

#include "md_exchange_t.h"
#include "demo_ctp_config.hpp"

#include <ploutus/protobuf/msg_t.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/utils/signal_parser_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/runtime/engine_t.h>

#include <protobuf/signal_t.pb.h>
#include <protobuf/subscription_t.pb.h>

#include <mutex>
#include <chrono>
#include <thread>
#include <fstream>
#include <stdexcept>
#include <algorithm>

using namespace ploutus;
using namespace ploutus::examples;
using ctp::md_exchange_t;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;
using ploutus::utils::signal_parser_t;
using ploutus::signal::signal_server_t;
using ploutus::runtime::engine_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_signal_t;

namespace
{
    class live_factor_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<live_factor_receptor_t>
    {
        public:
            live_factor_receptor_t(
                std::shared_ptr<sender_i> ss,
                std::string signal_name,
                std::string log_path)
                  : ss_(std::move(ss)),
                    signal_name_(std::move(signal_name)),
                    log_path_(std::move(log_path)),
                    log_(log_path_.c_str(), std::ios::out | std::ios::app)
            {
                if (!log_) throw std::runtime_error("cannot open signal log: " + log_path_);

                log_ << "# demo_ctp_signal_live signal=" << signal_name_
                     << " columns=row\\tvalue\\tcontract\\ttime\n";
                log_.flush();
            }

            void subscribe(const std::shared_ptr<live_factor_receptor_t>& self)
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
                        std::cout << "ACK_SIG " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }

                    case msg_t::ACK_MKT:
                    {
                        const auto& result = *static_cast<const subscription_result_t*>(msg.buf);
                        std::cout << "ACK_MKT " << result.name()
                                  << " accept=" << (result.is_accept() ? "yes" : "no") << "\n";
                        break;
                    }

                    case msg_t::PUB_SIG:
                    {
                        const auto& sig = *static_cast<const signal_t*>(msg.buf);
                        if (sig.name() != signal_name_) break;

                        std::size_t n = 0;
                        {
                            std::lock_guard<std::mutex> lock(mu_);
                            ++pub_count_;
                            n = pub_count_;
                            log_ << n << '\t' << sig.value() << '\t' << sig.contract()
                                 << '\t' << sig.time() << '\n';
                            log_.flush();
                        }

                        if (n <= max_print_)
                        {
                            std::cout << n << '\t' << sig.value() << '\t' << sig.contract()
                                      << '\t' << sig.time() << '\n';
                        }
                        break;
                    }

                    default:
                        break;
                }
            }

            std::size_t pub_count() const
            {
                std::lock_guard<std::mutex> lock(mu_);
                return pub_count_;
            }

            const std::string& log_path() const
            {
                return log_path_;
            }

        private:
            std::shared_ptr<sender_i> ss_;
            std::string signal_name_;
            std::string log_path_;
            std::ofstream log_;
            mutable std::mutex mu_;
            std::size_t pub_count_{0};
            const std::size_t max_print_ =
                static_cast<std::size_t>(std::max(1L, std::atol(getenv_or("PLOUTUS_PRINT_MAX_ROWS", "20").c_str())));
    };

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    ensure_trading_day_is_today();
    init_logging();
    print_banner("C++ demo: CTP live Md -> Signal Server -> log file");

    ctp_endpoint_t ctp_md;
    std::string err;
    if (!load_ctp_md_config(ctp_md, err))
    {
        std::cerr << "CTP Md config error: " << err << "\n\n"
                  << "Set PLOUTUS_CTP_CONFIG to a JSON file (see ctp_config.example.json)\n"
                  << "or export PLOUTUS_CTP_MD_IP, PLOUTUS_CTP_MD_BROKER, PLOUTUS_CTP_MD_USER,\n"
                  << "PLOUTUS_CTP_MD_PASSWORD.\n";
        return 1;
    }

    const auto signal_name = getenv_or("PLOUTUS_SIGNAL_NAME", "rb_tv_TYPE_5s");
    const auto log_path = getenv_or("PLOUTUS_SIGNAL_LOG", "signal_live.log");
    const int run_seconds = std::atoi(getenv_or("PLOUTUS_RUN_SECONDS", "300").c_str());

    std::cout << "md source     : CTP Md (live)\n";
    print_ctp_md_config_summary(ctp_md);
    std::cout << "ctp config from : "
              << getenv_or("PLOUTUS_CTP_CONFIG", "(environment variables)") << "\n";
    std::cout << "signal name   : " << signal_name << "\n";
    std::cout << "signal log    : " << log_path << "\n";
    std::cout << "pipeline      : CTP Md -> Ss -> one remote PUB_SIG -> log\n";
    if (run_seconds > 0)
    {
        std::cout << "run duration  : " << run_seconds << "s (PLOUTUS_RUN_SECONDS)\n";
    }
    else
    {
        std::cout << "run duration  : until Ctrl+C (PLOUTUS_RUN_SECONDS=0)\n";
    }

    load_signal_configs();

    if (!signal_parser_t::is_valid(signal_name))
    {
        std::cerr << "Invalid or unknown signal: " << signal_name << "\n"
                  << "Check signals.conf or run list_signals_conf.py / demo_list_signals_conf\n";
        return 1;
    }

    // Md 和 Ss 登记到 engine，退出前按依赖顺序关停（提前 return 时由析构兜底）
    engine_t engine;
    auto md = engine.add(engine_t::role_t::md,
                         std::make_shared<md_exchange_t>(ctp_md.ip, ctp_md.broker, ctp_md.user, ctp_md.password),
                         "ctp_md");
    auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");

    std::shared_ptr<live_factor_receptor_t> receptor;
    try
    {
        receptor = std::make_shared<live_factor_receptor_t>(ss, signal_name, log_path);
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << "\n";
        return 1;
    }
    receptor->subscribe(receptor);

    std::cout << "receiving live ticks / computing signal (Ctrl+C to stop)...\n";
    std::cout << "log columns   : row\\tvalue\\tcontract\\ttime\n";

    const auto started = std::chrono::steady_clock::now();
    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (run_seconds > 0)
        {
            const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - started).count();
            if (elapsed >= run_seconds)
            {
                std::cout << "\n--- PLOUTUS_RUN_SECONDS reached ---\n";
                break;
            }
        }
    }

    // 先停行情和 Ss，回调线程不再进 receptor，再读计数
    engine.shutdown();

    std::cout << "PUB_SIG rows  : " << receptor->pub_count() << "\n";
    std::cout << "wrote log     : " << receptor->log_path() << "\n";
    return receptor->pub_count() == 0 ? 1 : 0;
}
