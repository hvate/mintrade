/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_ctp_live — CTP 实盘入口：Md -> Ss -> regression -> Ts -> Td，订单真实发往柜台。
 * 配置路径全部写死在代码中，部署时无需 export 任何配置路径环境变量。
 *
 * 多个交易账户：ctp_config.json 的 run.accounts 里每个账户一项（td 条目、策略列表、风控文件），
 * 每个账户一套 Td + Ts + 订单流水，Md 和 Ss 共用；策略只往自己账户的 Ts 下单。
 * 没写 run.accounts 时只有 run.td_exchange 一个账户，跑 PLOUTUS_STRATEGY 一个策略、用全局 risk.conf。
 * CTP 交易流文件按账户放在 ctp_flow/td_<经纪商>_<账户>/（td 条目里的 flow_path 可改）。
 *
 * 编译：PLOUTUS_BUILD_CPP_EXAMPLES=ON、PLOUTUS_BUILD_CTP=ON。
 *
 * 运行：
 *   build/bin/demo_ctp_live
 *
 * 固定路径：
 *   CTP 连接配置   : /shared/ctp_config.json
 *   策略/信号配置  : /shared/  (signals.conf / symbol_list.conf /
 *                              strategy_info.conf / risk.conf / instrs.txt)
 *   日志文件       : /shared/log/trade_YYYYMMDDHHMM.log（启动时按本地时间生成）
 *                    PLOUTUS_LOG* 写文件；PLOUTUS_LOGC 文件+控制台双写；
 *                    std::cout 的进度输出仍只在控制台。
 *
 * 仍保留的运行参数环境变量（非配置路径）：
 *   PLOUTUS_RUN_SECONDS       运行时长（秒；0 = 直到策略自行停止）
 *   PLOUTUS_STRATEGY          策略名（默认 regression.smoke；只用于没写 strategies 的单账户）
 *   PLOUTUS_TRADING_DAY       交易日（不设时取本机当天；以 CTP 登录给的为准，不一致时提示）
 *   PLOUTUS_STATUS_INTERVAL   状态打印间隔（秒，默认 60）
 *   PLOUTUS_FLAT_WAIT         策略都停下后等收盘平仓走完的最长秒数（默认 30；0 = 不等）
 *   PLOUTUS_STRATEGY_THREAD   策略事件线程（默认 1 开；0 关，行情 / 回报在 Ss / Ts 线程上直接处理）
 *   PLOUTUS_STRATEGY_WAIT     事件线程空闲等待方式：blocking（默认）/ phased / yielding / busy_spin
 *   PLOUTUS_STRATEGY_CPU      第一个策略事件线程绑的核，后面的策略依次加 1；不设不绑
 *   PLOUTUS_ALERT_FILE        告警另外追加到这个 JSONL 文件（每行一条）；不设只写日志
 */

#include "demo_ctp_config.hpp"

#include <boost/filesystem.hpp>
#include <ploutus/trade/risk/risk_config_t.h>
#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>
#include <ploutus/log/logger_t.h>

#include "md_exchange_t.h"
#include "td_exchange_t.h"


#include <cmath>
#include <ctime>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace ploutus::examples;
using ploutus::i::sender_i;
using ploutus::log::logger_t;
using ploutus::trade::risk_config_t;
using ploutus::trade::account_state_t;
using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;
using ploutus::pricer::strategy::regression_t;
using ploutus::pricer::strategy::strategy_engine_config_t;
using ploutus::runtime::engine_t;

namespace
{
    constexpr const char* CONFIG_DIR = "/shared/";
    constexpr const char* LOG_DIR = "/shared/log/";
    constexpr const char* CTP_CONFIG_FILE = "/shared/ctp_config.json";

    std::string make_log_file()
    {
        const auto now = std::chrono::system_clock::now();
        const std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_r(&t, &tm);
        char stamp[16];
        std::strftime(stamp, sizeof(stamp), "%Y%m%d%H%M", &tm);
        return std::string(LOG_DIR) + "trade_" + stamp + ".log";
    }

    void init_live_logging()
    {
        boost::system::error_code ec;
        boost::filesystem::create_directories(LOG_DIR, ec);
        if (ec)
        {
            std::cerr << "cannot create log dir " << LOG_DIR << ": " << ec.message() << "\n";
            return;
        }

        const auto log_file = make_log_file();
        logger_t::reset(log_file, logger_t::level_t::VERB);
        std::cout << "log file        : " << log_file << "\n";
    }

    std::shared_ptr<sender_i> make_ctp_td(const ctp_endpoint_t& ep)
    {
        return std::make_shared<ctp::td_exchange_t>(ep.ip, ep.broker, ep.user, ep.password, ep.appid, ep.authcode, ep.flow_path);
    }

    struct strategy_run_t
    {
        std::string name;                    // strategy_info.conf 里的策略名
        std::shared_ptr<regression_t> strat;
    };

    // 一个账户跑起来的部分：Ts 和挂在它上面的策略
    struct account_run_t
    {
        std::string name;
        std::shared_ptr<trade_server_t> ts;
        std::vector<strategy_run_t> strategies;
    };

    // 风控文件：相对路径相对配置目录。先确认能读、是合法 JSON，免得 Ts 拿到空配置才发现
    bool resolve_risk_conf(const std::string& risk_conf, std::string& path, std::string& err)
    {
        path = risk_conf.front() == '/' ? risk_conf : std::string(CONFIG_DIR) + risk_conf;
        ploutus::json::document_t doc;
        if (!doc.parse_file(path))
        {
            err = "cannot read risk conf " + path + ": " + doc.error();
            return false;
        }

        if (!ploutus::json::is_object(doc.root()))
        {
            err = "risk conf " + path + " is not a JSON object";
            return false;
        }
        return true;
    }

    bool all_stopped(const std::vector<account_run_t>& accounts)
    {
        for (const auto& account : accounts)
        {
            for (const auto& run : account.strategies)
            {
                if (!run.strat->is_stop()) return false;
            }
        }
        return true;
    }

    // 每个策略都已平：实际持仓为 0、没有挂单和未确认单
    bool all_flat(const std::vector<account_run_t>& accounts)
    {
        for (const auto& account : accounts)
        {
            for (const auto& run : account.strategies)
            {
                if (!run.strat->is_flat()) return false;
            }
        }
        return true;
    }

    // 策略停下（STOPPED）时收盘平仓单可能还没发出或还没成交：等它走完再关停，
    // 否则 Td 先断开，平仓结果收不到。超时还没平的逐个打 ERROR，交给人工处理。
    void wait_flat(const std::vector<account_run_t>& accounts, int wait_seconds)
    {
        if (wait_seconds <= 0) return;

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(wait_seconds);
        while (!all_flat(accounts) && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        for (const auto& account : accounts)
        {
            for (const auto& run : account.strategies)
            {
                if (run.strat->is_flat()) continue;

                PLOUTUS_LOGE("[demo_ctp_live] {} {} not flat after {}s: position={} working_orders={}, check the counter",
                    account.name, run.name, wait_seconds, run.strat->get_position(), run.strat->has_working_orders());
                std::cout << "NOT FLAT       : [" << account.name << "] " << run.name << " position=" << run.strat->get_position()
                          << " working_orders=" << (run.strat->has_working_orders() ? "yes" : "no") << "\n";
            }
        }
    }

    void print_signal_summary(const std::shared_ptr<regression_t>& strat)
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

    // 账户状态视图（Ts account_state）：柜台连接、停止交易、保证金、在途 / 待核对订单、对账告警、各合约持仓。
    void print_account_state(const std::string& name, const account_state_t& state)
    {
        std::cout << "[" << name << "] account state\n";
        std::cout << "td state       : " << ploutus::protobuf::td_session_t::state_t_Name(state.td_state)
                  << " trading_day=" << (state.trading_day.empty() ? "-" : state.trading_day) << "\n";
        std::cout << "halted         : " << (state.guard.halted ? "yes (" + state.guard.halt_reason + ")" : std::string("no"))
                  << " daily_pnl=" << (state.guard.daily_pnl ? std::to_string(*state.guard.daily_pnl) : std::string("-")) << "\n";
        std::cout << "margin         : " << std::fixed << std::setprecision(2) << state.ledger.total_margin << " / "
                  << state.ledger.margin_budget << (state.ledger.budget_from_conf ? " (risk.conf)" : " (CTP)") << "\n";
        std::cout << "orders         : live=" << state.live_orders << " inflight=" << state.ledger.inflight_orders
                  << " pending=" << state.pending_requests << " unresolved=" << state.unresolved_orders
                  << " adopted=" << state.adopted_orders << "\n";
        std::cout << "reconcile      : margin_mismatch=" << state.margin_mismatch << " headroom_shortfall=" << state.headroom_shortfall
                  << " position_mismatch=" << state.position_mismatch << "\n";
        for (const auto& row : state.ledger.contracts)
        {
            const auto& p = row.position;
            std::cout << "  " << row.contract << " long " << p.bought_yesterday << "/" << p.bought << " short "
                      << p.shorten_yesterday << "/" << p.shorten << " (yd/td) margin=" << p.margin_cost << "\n";
        }
    }

    void print_live_warning(const ctp_runtime_config_t& ctp_cfg)
    {
        std::cout << "\n*** LIVE TRADING DEMO ***\n"
                  << "Real CTP Md + Td — orders go to the broker. Use SimNow / simulation account.\n"
                  << "Accounts: " << ctp_cfg.accounts.size() << " (strategies from " << CONFIG_DIR << "strategy_info.conf).\n\n";
    }

    int run_live(const ctp_runtime_config_t& ctp_cfg)
    {
        // 交易日以 CTP 登录给的为准；手工设了 PLOUTUS_TRADING_DAY 而和 CTP 不一致时提示
        const bool trading_day_from_env = std::getenv("PLOUTUS_TRADING_DAY") != nullptr;
        ensure_trading_day_is_today();
        print_banner("C++ demo: CTP live — Md -> Ss -> regression -> Ts -> Td");
        print_live_warning(ctp_cfg);

        load_backtest_configs();

        const int run_seconds = std::atoi(getenv_or("PLOUTUS_RUN_SECONDS", "0").c_str());
        const int status_interval = std::atoi(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str());
        const int flat_wait_seconds = std::atoi(getenv_or("PLOUTUS_FLAT_WAIT", "30").c_str());
        if (run_seconds > 0)
        {
            std::cout << "run duration   : " << run_seconds << " s (then stop)\n";
        }
        else
        {
            std::cout << "run duration   : until every strategy stops (set PLOUTUS_RUN_SECONDS to limit)\n";
        }
        std::cout << "dry run         : no (real CTP Td)\n";

        // 连柜台之前先把每个账户的风控文件查一遍，有错直接退出
        std::vector<std::string> risk_paths;
        for (const auto& account : ctp_cfg.accounts)
        {
            std::string path;
            std::string err;
            if (!account.risk_conf.empty() && !resolve_risk_conf(account.risk_conf, path, err))
            {
                std::cerr << "account " << account.name << ": " << err << "\n";
                return 1;
            }
            risk_paths.push_back(path);
        }

        install_alert_file_from_env();

        // 各组件登记到 engine，退出前按依赖顺序关停（提前 return 时由析构兜底）
        engine_t engine;
        auto md = engine.add(engine_t::role_t::md,
                             std::make_shared<ctp::md_exchange_t>(
                                 ctp_cfg.md.ip, ctp_cfg.md.broker, ctp_cfg.md.user, ctp_cfg.md.password),
                             "ctp_md");
        auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");

        // 订单流水：每个账户每个 CTP 交易日一个文件，重启后 Ts 单号接着编、旧挂单挂回原策略
        const auto journal_dir = getenv_or("PLOUTUS_ORDER_JOURNAL_DIR", "journal");
        boost::filesystem::create_directories(journal_dir);
        const int login_wait_seconds = std::atoi(getenv_or("PLOUTUS_TD_LOGIN_WAIT", "60").c_str());
        const std::chrono::seconds login_wait(login_wait_seconds > 0 ? login_wait_seconds : 60);

        // 每个账户一套 Td + Ts，策略只往自己账户的 Ts 下单
        std::vector<account_run_t> accounts;
        int strategy_index = 0;   // 跨账户给策略编号，PLOUTUS_STRATEGY_CPU 按它错开绑核
        for (size_t i = 0; i < ctp_cfg.accounts.size(); ++i)
        {
            const auto& account = ctp_cfg.accounts[i];
            account_run_t run;
            run.name = account.name;
            std::cout << "\n--- account " << account.name << " ---\n";

            auto td = engine.add(engine_t::role_t::td, make_ctp_td(account.td), "ctp_td:" + account.name);
            // 账户名进 Ts / 账本 / 账户关卡的日志标签（"[trade_server:<账户>]"）和告警来源（"ts:<账户>"）
            if (risk_paths[i].empty())
            {
                run.ts = trade_server_t::new_trade_server(td, true, account.name);
                std::cout << "risk conf      : " << CONFIG_DIR << "risk.conf (global)\n";
            }
            else
            {
                const auto risk_path = risk_paths[i];
                run.ts = trade_server_t::new_trade_server_with_config(td, [risk_path] { return risk_config_t::from_file(risk_path); }, true,
                    account.name);
                std::cout << "risk conf      : " << risk_path << "\n";
            }
            engine.add(engine_t::role_t::trade, run.ts, "ts:" + account.name);

            // 等 Td 登录拿到交易日（夜盘属于下一个交易日）再开流水；之后换交易日重新登录时 Ts 自动换文件
            const auto journal_path = run.ts->open_daily_journal(journal_dir, account.td.user, login_wait);
            if (journal_path.empty())
            {
                std::cerr << "cannot open order journal in " << journal_dir << " (no CTP trading day within " << login_wait.count()
                          << " s, Td not logged in? set PLOUTUS_TD_LOGIN_WAIT to wait longer)\n";
                return 1;
            }
            const auto ctp_day = run.ts->td_trading_day();
            std::cout << "order journal  : " << journal_path << " (CTP trading day " << ctp_day << ")\n";
            if (trading_day_from_env && trading_day() != ctp_day)
            {
                std::cout << "trading day    : PLOUTUS_TRADING_DAY=" << trading_day() << " differs from CTP, strategies use " << ctp_day << "\n";
            }
            std::cout << "flow path      : " << ctp::td_flow_path(account.td.broker, account.td.user, account.td.flow_path) << "\n";
            run.ts->init_query();

            const auto names = account.strategies.empty() ? std::vector<std::string>{ strategy_name() } : account.strategies;
            for (const auto& name : names)
            {
                const auto engine_config = strategy_engine_from_env(strategy_index++);
                auto strat = engine.add(engine_t::role_t::strategy, regression_t::new_strategy(name, ctp_day, run.ts, ss, engine_config), name);
                std::cout << "strategy       : " << name << " (trade contract " << strat->get_trade_contract() << ", event thread "
                          << (engine_config.threaded ? strategy_engine_config_t::wait_name(engine_config.wait) : "off") << ")\n";
                run.strategies.push_back({ name, strat });
            }
            accounts.push_back(std::move(run));
        }

        std::cout << "\n--- pipeline ---\n";
        std::cout << "1. CTP Md              : live market data (shared)\n";
        std::cout << "2. Signal Server (Ss)  : factors from signals.conf (shared)\n";
        std::cout << "3. Trade Server (Ts)   : one per account, CTP Td (real orders)\n";
        std::cout << "4. regression strategy : bound to its account's Ts, one event thread each (PLOUTUS_STRATEGY_THREAD)\n\n";

        std::cout << "--- run (strat.start; CTP callbacks drive the loop) ---\n";
        for (const auto& account : accounts)
        {
            for (const auto& run : account.strategies)
            {
                run.strat->start();
            }
        }

        const auto t0 = std::chrono::steady_clock::now();
        auto last_status = t0;
        while (!all_stopped(accounts))
        {
            const auto now = std::chrono::steady_clock::now();
            if (run_seconds > 0)
            {
                const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - t0).count();
                if (elapsed >= run_seconds)
                {
                    std::cout << "\n--- PLOUTUS_RUN_SECONDS reached, stopping ---\n";
                    for (const auto& account : accounts)
                    {
                        for (const auto& run : account.strategies)
                        {
                            run.strat->stop();
                        }
                    }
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
                    for (const auto& account : accounts)
                    {
                        print_account_state(account.name, account.ts->account_state());
                        for (const auto& run : account.strategies)
                        {
                            const auto& strat = run.strat;
                            std::cout << "[" << account.name << "] " << run.name << "\n";
                            std::cout << "strategy ticks : " << strat->get_count() << "\n";
                            std::cout << "total pnl      : " << std::fixed << std::setprecision(2)
                                      << strat->get_pnl() << "\n";
                            print_signal_summary(strat);
                        }
                    }
                }
            }

            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

        // 策略停下后行情和回报还在走：等收盘平仓单发出并成交
        wait_flat(accounts, flat_wait_seconds);

        // 先把各 Ts 队列里的单和回报处理完，再按 策略 → Md → Ss → Ts → Td 关停；
        // 之后不再有行情和回报进来，下面的汇总是静止快照。
        // 注意：shutdown 不平仓、不撤单；上面 wait_flat 只等策略自己的收盘平仓，超时不代平
        for (const auto& account : accounts)
        {
            account.ts->wait_idle();
            std::cout << "\n";
            print_account_state(account.name, account.ts->account_state());
        }
        engine.shutdown();

        for (const auto& account : accounts)
        {
            for (const auto& run : account.strategies)
            {
                const auto& strat = run.strat;
                std::cout << "\n=== [" << account.name << "] " << run.name << " ===\n";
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
            }
        }

        return 0;
    }
}

int main()
{
    init_live_logging();

    // 配置路径写死：覆盖任何外部同名变量，避免部署时误指向别的目录。
    setenv("PLOUTUS_CONFIG_DIR", CONFIG_DIR, 1);

    // 用 exchanges 里的哪个 md / td 条目由 /shared/ctp_config.json 的 run 块决定；
    // 清掉外部同名变量，防止误指向别的 exchanges 条目。
    unsetenv("PLOUTUS_CTP_MD_KEY");
    unsetenv("PLOUTUS_CTP_TD_KEY");

    // 强制实盘：即便外部设了 PLOUTUS_DEMO_DRY_RUN=1 也覆盖为 0。
    setenv("PLOUTUS_DEMO_DRY_RUN", "0", 1);

    ctp_runtime_config_t ctp_cfg;
    std::string err;
    // 直接传固定路径，绕开 load_ctp_config() 对 PLOUTUS_CTP_CONFIG 的读取。
    if (!load_ctp_config_from_json(CTP_CONFIG_FILE, ctp_cfg, err))
    {
        std::cerr << "CTP config error: " << err << "\n\n"
                  << "Expected CTP config : " << CTP_CONFIG_FILE << "\n"
                  << "Expected config dir : " << CONFIG_DIR << "\n";
        return 1;
    }

    print_ctp_config_summary(ctp_cfg);
    std::cout << "ctp config from : " << CTP_CONFIG_FILE << "\n";
    std::cout << "config dir      : " << CONFIG_DIR << "\n";
    std::cout << "ctp mode        : live (real CTP Td, dry-run disabled)\n";

    // 建流文件目录失败、柜台 API 建不出来等会抛异常：打印原因退出（engine 析构时先停掉已起的组件）
    try
    {
        return run_live(ctp_cfg);
    }
    catch (const std::exception& e)
    {
        std::cerr << "demo_ctp_live failed: " << e.what() << "\n";
        return 1;
    }
}
