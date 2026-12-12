/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Shared helpers for demo_ctp_live (connect / strategy / full modes).
 */
#ifndef PLOUTUS_EXAMPLES_DEMO_CTP_COMMON_HPP
#define PLOUTUS_EXAMPLES_DEMO_CTP_COMMON_HPP

#include "demo_common.hpp"
#include "demo_ctp_config.hpp"

#include <ploutus/time/calendar_time_t.h>
#include <ploutus/trade/trade_server_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>

#include "md_exchange_t.h"
#include "td_exchange_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "protobuf/subscription_t.pb.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace ploutus
{
    namespace examples
    {
    namespace ctp_demo
    {
    using ctp::md_exchange_t;
    using ctp::td_exchange_t;
    using ploutus::pricer::strategy::regression_t;
    using ploutus::signal::signal_server_t;
    using ploutus::trade::trade_server_t;
    using ploutus::runtime::engine_t;
    using ploutus::i::sender_i;
    using ploutus::i::receptor_i;
    using ploutus::protobuf::msg_t;
    using ploutus::protobuf::place_order_t;
    using ploutus::protobuf::order_result_t;
    using ploutus::protobuf::query_order_t;
    using ploutus::protobuf::query_position_t;
    using ploutus::protobuf::query_customercapital_t;
    using ploutus::protobuf::subscription_t;
    using ploutus::time::calendar_time_t;

    enum class ctp_live_mode_t
    {
        connect,
        strategy,
        full,
    };

    inline void print_ctp_live_usage(const char* prog)
    {
        std::cerr
            << "Usage: " << prog << " [--connect|--strategy|--full]\n"
            << "  connect  — CTP Md+Td login, subscribe market, optional position query (no strategy)\n"
            << "  strategy — Md -> Ss -> regression -> Ts -> Td (supports PLOUTUS_DEMO_DRY_RUN)\n"
            << "  full     — same as strategy with detailed pipeline docs / warnings\n"
            << "Mode also via PLOUTUS_CTP_MODE=connect|strategy|full (default: connect).\n";
    }

    inline bool parse_mode_token(const std::string& token, ctp_live_mode_t& out)
    {
        if (token == "connect" || token == "md-only" || token == "connect-only")
        {
            out = ctp_live_mode_t::connect;
            return true;
        }

        if (token == "strategy" || token == "strat")
        {
            out = ctp_live_mode_t::strategy;
            return true;
        }

        if (token == "full" || token == "pipeline")
        {
            out = ctp_live_mode_t::full;
            return true;
        }
        return false;
    }

    inline bool parse_ctp_live_mode(int argc, char** argv, ctp_live_mode_t& out)
    {
        for (int i = 1; i < argc; ++i)
        {
            std::string arg = argv[i];
            if (arg == "--help" || arg == "-h")
            {
                print_ctp_live_usage(argv[0]);
                std::exit(0);
            }

            if (arg.size() > 2 && arg.compare(0, 2, "--") == 0)
            {
                arg = arg.substr(2);
            }

            if (parse_mode_token(arg, out))
            {
                return true;
            }
            std::cerr << "Unknown mode flag: " << argv[i] << "\n";
            print_ctp_live_usage(argv[0]);
            return false;
        }

        const auto env = getenv_or("PLOUTUS_CTP_MODE", "connect");
        if (!parse_mode_token(env, out))
        {
            std::cerr << "Invalid PLOUTUS_CTP_MODE: " << env << "\n";
            print_ctp_live_usage(argv[0]);
            return false;
        }
        return true;
    }

    inline const char* mode_name(const ctp_live_mode_t mode)
    {
        switch (mode)
        {
            case ctp_live_mode_t::connect:
                return "connect";
            case ctp_live_mode_t::strategy:
                return "strategy";
            case ctp_live_mode_t::full:
                return "full";
        }
        return "connect";
    }

    inline bool demo_dry_run_enabled()
    {
        const auto v = getenv_or("PLOUTUS_DEMO_DRY_RUN", "");
        return v == "1" || v == "true" || v == "yes";
    }

    /** Logs place orders; responds NEW+REJECT so the strategy does not hang. */
    class td_dry_run_t final : public sender_i
    {
        public:
            void send(msg_t& req, std::shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::QUE_ORD || req.type == msg_t::ABT_ORD)
                {
                    std::cout << "[dry-run] ignore msg type=" << req.type << "\n";
                    return;
                }

                if (req.type == msg_t::PLC_ORD)
                {
                    const auto& o = *static_cast<const place_order_t*>(req.buf);
                    std::cout << "[dry-run] PLC_ORD contract=" << o.contract()
                              << " price=" << o.price() << " vol=" << o.volume()
                              << " dir=" << o.direction() << " tc=" << o.time_condition()
                              << "\n";
                    emit_reject(o, receptor);
                    return;
                }

                if (req.type == msg_t::BAT_PLC_ORD)
                {
                    std::cout << "[dry-run] BAT_PLC_ORD (not expanded; use single orders in smoke)\n";
                    return;
                }
                std::cout << "[dry-run] unhandled msg type=" << req.type << "\n";
            }

        private:
            static void emit_reject(const place_order_t& proto_order, const std::shared_ptr<receptor_i>& receptor)
            {
                order_result_t result;
                result.set_status(order_result_t::NEW);
                result.set_contract(proto_order.contract());
                result.set_direction(proto_order.direction());
                result.set_logical_id(proto_order.logical_id());
                result.set_remain_volume(proto_order.volume());
                result.set_cancel_volume(0);
                result.set_filled_volume(0);
                result.set_target_px(proto_order.price());
                result.set_target_vo(0);
                result.set_time_condition(proto_order.time_condition());

                const auto id = calendar_time_t::local_time().nano_since_epoch();
                result.set_timestamp(id);
                result.set_exchange_id("dry-run");
                result.set_local_id(id);
                result.set_done(false);
                msg_t rsp = {msg_t::ORD_STS, &result};
                receptor->recv(rsp);

                result.set_status(order_result_t::REJECT);
                result.set_done(true);
                receptor->recv(rsp);
            }
    };

    inline std::shared_ptr<sender_i> make_ctp_td(const ctp_endpoint_t& ep)
    {
        if (!ep.appid.empty() || !ep.authcode.empty())
        {
            return std::make_shared<td_exchange_t>(
                ep.ip, ep.broker, ep.user, ep.password, ep.appid, ep.authcode);
        }

        return std::make_shared<td_exchange_t>(ep.ip, ep.broker, ep.user, ep.password);
    }

    inline void print_signal_summary(const std::shared_ptr<regression_t>& strat)
    {
        const double pos = strat->get_pos_signal();
        const double neg = strat->get_neg_signal();
        std::cout << "pos_signal     : ";
        if (std::isnan(pos))
        {
            std::cout << "n/a\n";
        }
        else
        {
            std::cout << pos << "\n";
        }
        std::cout << "neg_signal     : ";
        if (std::isnan(neg))
        {
            std::cout << "n/a\n";
        }
        else
        {
            std::cout << neg << "\n";
        }
    }

    inline void print_strategy_warning(const bool dry_run, const bool verbose)
    {
        if (verbose)
        {
            std::cout << "\n"
                      << "╔══════════════════════════════════════════════════════════════╗\n"
                      << "║  警告：本程序连接 CTP 柜台，策略可能自动报单与成交。          ║\n";
            if (dry_run)
            {
                std::cout << "║  当前 dry-run：仅 CTP 行情，报单只打印、不发送到柜台。       ║\n";
            }
            else
            {
                std::cout << "║  · SimNow 仿真：建议使用专用仿真账号，勿用生产密码。          ║\n"
                          << "║  · 生产环境：务必确认 strategy_info.conf 中 size / 风控参数。 ║\n"
                          << "║  · 首次测试请设 PLOUTUS_DEMO_DRY_RUN=1 或 PLOUTUS_RUN_SECONDS。║\n";
            }
            std::cout << "╚══════════════════════════════════════════════════════════════╝\n\n";
            return;
        }

        std::cout << "\n*** LIVE TRADING DEMO ***\n";
        if (dry_run)
        {
            std::cout << "PLOUTUS_DEMO_DRY_RUN=1: CTP market data only; orders are logged, not sent.\n";
        }
        else
        {
            std::cout << "Real CTP Md + Td — orders go to the broker. Use SimNow / simulation account.\n";
            std::cout << "Set PLOUTUS_DEMO_DRY_RUN=1 to test signals without sending orders.\n";
        }

        std::cout << "Default strategy: " << strategy_name()
                  << " (see strategy_info.conf in PLOUTUS_CONFIG_DIR).\n\n";
    }

    inline std::vector<std::string> connect_subscribe_contracts()
    {
        const auto custom = getenv_or("PLOUTUS_SUB_CONTRACT", "");
        if (!custom.empty())
        {
            return {custom};
        }

        const auto from_instrs = load_instrs(instrs_file());
        if (!from_instrs.empty())
        {
            return from_instrs;
        }
        return {dump_contract()};
    }

    class connect_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<connect_receptor_t>
    {
        public:
            explicit connect_receptor_t(std::shared_ptr<sender_i> md) : md_(std::move(md)) {}

            void subscribe_contracts(const std::vector<std::string>& contracts)
            {
                const auto self = shared_from_this();
                for (const auto& contract : contracts)
                {
                    subscription_t sub;
                    sub.set_name(contract);
                    sub.set_is_local(false);
                    msg_t msg{msg_t::SUB_MKT, &sub};
                    md_->send(msg, self);
                    std::cout << "SUB_MKT        : " << contract << "\n";
                }
            }

            void query_position_and_capital(const std::shared_ptr<sender_i>& td)
            {
                if (getenv_or("PLOUTUS_CONNECT_SKIP_QUERY", "") == "1")
                {
                    std::cout << "position query : skipped (PLOUTUS_CONNECT_SKIP_QUERY=1)\n";
                    return;
                }
                td_ = td;
                capital_query_sent_ = false;
                const auto self = shared_from_this();
                query_order_t query;
                query.set_contract("");
                query.set_kind(query_order_t::POSITION);
                msg_t msg{msg_t::QUE_ORD, &query};
                td_->send(msg, self);
                std::cout << "QUE_ORD        : POSITION\n";
            }

            void send_customer_capital_query()
            {
                if (capital_query_sent_ || !td_)
                {
                    return;
                }
                capital_query_sent_ = true;
                const auto self = shared_from_this();
                query_order_t query;
                query.set_contract("");
                query.set_kind(query_order_t::CUSTOMERCAPITAL);
                msg_t msg{msg_t::QUE_ORD, &query};
                td_->send(msg, self);
                std::cout << "QUE_ORD        : CUSTOMERCAPITAL\n";
            }

            void recv(const msg_t& msg) override
            {
                switch (msg.type)
                {
                    case msg_t::ACK_MKT:
                        ++ack_mkt_;
                        break;
                    case msg_t::PUB_MKT:
                        ++pub_mkt_;
                        break;
                    case msg_t::POS_STS:
                    {
                        const auto& pos = *static_cast<const query_position_t*>(msg.buf);
                        std::cout << "[query] position entries=" << pos.info_size() << "\n";
                        for (int i = 0; i < pos.info_size(); ++i)
                        {
                            const auto& e = pos.info(i);
                            std::cout << "  " << e.contract() << " position=" << e.position()
                                      << " today=" << e.todayposition() << "\n";
                        }

                        send_customer_capital_query();
                        break;
                    }
                    case msg_t::CUSCAP_STS:
                    {
                        const auto& cap = *static_cast<const query_customercapital_t*>(msg.buf);
                        std::cout << "[query] capital entries=" << cap.info_size() << "\n";
                        for (int i = 0; i < cap.info_size(); ++i)
                        {
                            const auto& e = cap.info(i);
                            std::cout << "  available=" << e.availablecapital()
                                      << " market_value=" << e.marketvalue() << "\n";
                        }
                        break;
                    }
                    default:
                        break;
                }
            }

            size_t pub_mkt_count() const { return pub_mkt_; }
            size_t ack_mkt_count() const { return ack_mkt_; }

        private:
            std::shared_ptr<sender_i> md_;
            std::shared_ptr<sender_i> td_;
            bool capital_query_sent_ = false;
            size_t pub_mkt_ = 0;
            size_t ack_mkt_ = 0;
    };

    inline int run_connect_mode(const ctp_runtime_config_t& ctp_cfg)
    {
        print_banner("C++ demo: CTP live — connect (Md+Td, no strategy)");

        const int run_seconds = std::atoi(getenv_or("PLOUTUS_RUN_SECONDS", "300").c_str());
        const int status_interval = std::atoi(getenv_or("PLOUTUS_STATUS_INTERVAL", "30").c_str());
        const int query_delay = std::atoi(getenv_or("PLOUTUS_CONNECT_QUERY_DELAY", "5").c_str());

        auto md = std::make_shared<md_exchange_t>(
            ctp_cfg.md.ip, ctp_cfg.md.broker, ctp_cfg.md.user, ctp_cfg.md.password);
        auto td = make_ctp_td(ctp_cfg.td);

        const auto contracts = connect_subscribe_contracts();
        auto receptor = std::make_shared<connect_receptor_t>(md);
        receptor->subscribe_contracts(contracts);

        std::cout << "\n--- pipeline ---\n";
        std::cout << "1. CTP Md              : login + subscribe (SUB_MKT)\n";
        std::cout << "2. CTP Td              : login";
        if (query_delay > 0)
        {
            std::cout << ", POSITION after " << query_delay << " s, then CUSTOMERCAPITAL\n";
        }
        else
        {
            std::cout << "\n";
        }
        std::cout << "3. Strategy            : (none)\n\n";

        const auto t0 = std::chrono::steady_clock::now();
        auto last_status = t0;
        bool queried = false;

        while (true)
        {
            const auto now = std::chrono::steady_clock::now();
            const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - t0).count();
            if (run_seconds > 0 && elapsed >= run_seconds)
            {
                std::cout << "\n--- PLOUTUS_RUN_SECONDS reached ---\n";
                break;
            }

            if (!queried && query_delay >= 0 && elapsed >= query_delay)
            {
                queried = true;
                receptor->query_position_and_capital(td);
            }

            if (status_interval > 0)
            {
                const auto since_status =
                    std::chrono::duration_cast<std::chrono::seconds>(now - last_status).count();
                if (since_status >= status_interval)
                {
                    last_status = now;
                    std::cout << "\n--- status (" << elapsed << "s) ---\n";
                    std::cout << "ACK_MKT        : " << receptor->ack_mkt_count() << "\n";
                    std::cout << "PUB_MKT ticks  : " << receptor->pub_mkt_count() << "\n";
                }
            }

            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

        std::cout << "\n--- session summary ---\n";
        std::cout << "ACK_MKT        : " << receptor->ack_mkt_count() << "\n";
        std::cout << "PUB_MKT ticks  : " << receptor->pub_mkt_count() << "\n";
        return 0;
    }

    inline int run_strategy_mode(const ctp_runtime_config_t& ctp_cfg, const bool verbose)
    {
        const bool dry_run = demo_dry_run_enabled();
        if (verbose)
        {
            print_banner("C++ demo: CTP live — full pipeline (Md → Ss → Strategy → Ts → Td)");
        }
        else
        {
            print_banner("C++ demo: CTP live — strategy (Md → Ss → regression → Td)");
        }

        print_strategy_warning(dry_run, verbose);

        load_backtest_configs();

        const int run_seconds = std::atoi(getenv_or("PLOUTUS_RUN_SECONDS", "0").c_str());
        const int status_interval = std::atoi(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str());
        if (run_seconds > 0)
        {
            std::cout << "run duration   : " << run_seconds << " s (then stop)\n";
        }
        else
        {
            std::cout << "run duration   : until strategy stops (set PLOUTUS_RUN_SECONDS to limit)\n";
        }
        std::cout << "dry run         : " << (dry_run ? "yes (no CTP Td)" : "no (real CTP Td)") << "\n";

        // 各组件登记到 engine，退出前按依赖顺序关停（提前 return 时由析构兜底）
        engine_t engine;
        auto md = engine.add(engine_t::role_t::md,
                             std::make_shared<md_exchange_t>(
                                 ctp_cfg.md.ip, ctp_cfg.md.broker, ctp_cfg.md.user, ctp_cfg.md.password),
                             "ctp_md");

        std::shared_ptr<sender_i> td;
        if (dry_run)
        {
            td = std::make_shared<td_dry_run_t>();
        }
        else
        {
            td = make_ctp_td(ctp_cfg.td);
        }

        engine.add(engine_t::role_t::td, td, dry_run ? "td_dry_run" : "ctp_td");

        auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
        auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
        auto strat = engine.add(engine_t::role_t::strategy,
                                regression_t::new_strategy(strategy_name(), trading_day(), ts, ss),
                                strategy_name());

        std::cout << "\n--- pipeline ---\n";
        std::cout << "1. CTP Md              : live market data\n";
        std::cout << "2. Signal Server (Ss)  : factors from signals.conf\n";
        std::cout << "3. Trade Server (Ts)   : ";
        std::cout << (dry_run ? "dry-run (log only)\n" : "CTP Td (real orders)\n");
        std::cout << "4. regression strategy : " << strategy_name() << "\n";
        std::cout << "trade contract : " << strat->get_trade_contract() << "\n\n";

        std::cout << "--- run (strat.start; CTP callbacks drive the loop) ---\n";
        strat->start();

        const auto t0 = std::chrono::steady_clock::now();
        auto last_status = t0;
        while (!strat->is_stop())
        {
            const auto now = std::chrono::steady_clock::now();
            if (run_seconds > 0)
            {
                const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - t0).count();
                if (elapsed >= run_seconds)
                {
                    std::cout << "\n--- PLOUTUS_RUN_SECONDS reached, stopping ---\n";
                    strat->stop();
                    break;
                }
            }

            if (status_interval > 0)
            {
                const auto since_status =
                    std::chrono::duration_cast<std::chrono::seconds>(now - last_status).count();
                if (since_status >= status_interval)
                {
                    last_status = now;
                    std::cout << "\n--- status (" << since_status << "s) ---\n";
                    std::cout << "strategy ticks : " << strat->get_count() << "\n";
                    std::cout << "total pnl      : " << std::fixed << std::setprecision(2)
                              << strat->get_pnl() << "\n";
                    print_signal_summary(strat);
                }
            }

            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

        // 先把 Ts 队列里的单和回报处理完，再按 策略 → Md → Ss → Ts → Td 关停；汇总是静止快照。
        // shutdown 不平仓、不撤单
        ts->wait_idle();
        engine.shutdown();

        std::cout << "\n--- session summary ---\n";
        std::cout << "strategy ticks : " << strat->get_count() << "\n";
        std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
        std::cout << "total pnl      : " << std::fixed << std::setprecision(2) << strat->get_pnl() << "\n";
        std::cout << "last update ns : " << strat->get_lastupdate() << "\n";
        print_signal_summary(strat);

        std::cout << "\n--- strategy status ---\n";
        strat->show_status();

        std::cout << "\n--- positions ---\n";
        strat->show_position();

        std::cout << "\n--- pnl detail ---\n";
        strat->show_pnl();

        return 0;
    }

    } // namespace ctp_demo
    } // namespace examples
} // namespace ploutus

#endif
