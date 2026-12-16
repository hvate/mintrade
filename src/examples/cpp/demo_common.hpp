/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_common — 示例共用的小工具：仓库 / 配置 / 回放目录的查找，交易日，策略引擎和告警出口的环境变量配置。
 */
#ifndef PLOUTUS_EXAMPLES_DEMO_COMMON_HPP
#define PLOUTUS_EXAMPLES_DEMO_COMMON_HPP

#include <ploutus/conf/conf_t.h>
#include <ploutus/log/logger_t.h>
#include <ploutus/monitor/alert_center_t.h>
#include <ploutus/pricer/strategy/strategy_engine_t.h>

#include <boost/filesystem.hpp>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef __linux__
#include <unistd.h>
#endif

namespace ploutus
{
    namespace examples
    {
    inline std::string getenv_or(const char* key, const std::string& fallback)
    {
        const char* v = std::getenv(key);
        return v ? std::string(v) : fallback;
    }

    inline std::wstring utf8_to_wpath(const std::string& utf8)
    {
        return std::wstring(utf8.begin(), utf8.end());
    }

    /** demo 可执行文件所在目录（从 CMake 产物运行时是 build/bin） */
    inline std::string executable_dir()
    {
    #ifdef __linux__
        char buf[4096];
        const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n > 0)
        {
            buf[n] = '\0';
            return boost::filesystem::path(buf).parent_path().string();
        }
    #endif
        return boost::filesystem::current_path().string();
    }

    /** 仓库根目录：依次取 PLOUTUS_REPO_ROOT、PLOUTUS_HOME / PLOUTUS_BUILD，都没有时取可执行文件的 ../../ */
    inline std::string detect_repo_root()
    {
        const auto custom = getenv_or("PLOUTUS_REPO_ROOT", "");
        if (!custom.empty()) return custom;

        for (const char* key : {"PLOUTUS_HOME", "PLOUTUS_BUILD"})
        {
            const auto home = getenv_or(key, "");
            if (home.empty()) continue;

            boost::filesystem::path p(home);
            if (p.filename().string() == "ploutus" && p.parent_path().filename().string() == "build") return p.parent_path().parent_path().string();

            if (boost::filesystem::is_directory(p / "src" / "adapters")) return p.string();
        }
        const boost::filesystem::path candidate =
            boost::filesystem::path(executable_dir()) / ".." / "..";
        if (boost::filesystem::is_directory(candidate / "src" / "adapters")) return boost::filesystem::absolute(candidate).string();
        return "";
    }

    inline bool path_is_usable_config_dir(const boost::filesystem::path& candidate)
    {
        return boost::filesystem::is_directory(candidate)
               || boost::filesystem::exists(candidate / "instrs.txt");
    }

    inline std::string normalize_display_path(const boost::filesystem::path& path)
    {
        boost::system::error_code ec;
        const boost::filesystem::path canonical = boost::filesystem::canonical(path, ec);
        if (!ec) return canonical.string();

        return boost::filesystem::absolute(path).string();
    }

    /** 相对路径依次按当前目录、仓库根目录、可执行文件目录找 */
    inline std::string resolve_existing_path(const std::string& path)
    {
        if (path.empty()) return path;
        namespace fs = boost::filesystem;
        const fs::path p(path);
        if (p.is_absolute() && fs::exists(p)) return p.string();

        const fs::path cwd_rel = fs::absolute(p);
        if (fs::exists(cwd_rel)) return normalize_display_path(cwd_rel);

        const auto repo = detect_repo_root();
        if (!repo.empty())
        {
            const fs::path repo_rel = fs::path(repo) / p;
            if (fs::exists(repo_rel)) return normalize_display_path(repo_rel);
        }
        const fs::path exe_rel = fs::path(executable_dir()) / p;
        if (fs::exists(exe_rel)) return normalize_display_path(exe_rel);
        return path;
    }

    inline std::string resolve_config_dir(const std::string& dir)
    {
        if (dir.empty()) return dir;
        namespace fs = boost::filesystem;
        const fs::path p(dir);
        if (p.is_absolute() && path_is_usable_config_dir(p)) return p.string();

        const fs::path cwd_rel = fs::absolute(p);
        if (path_is_usable_config_dir(cwd_rel)) return normalize_display_path(cwd_rel);

        const auto repo = detect_repo_root();
        if (!repo.empty())
        {
            const fs::path repo_rel = fs::path(repo) / p;
            if (path_is_usable_config_dir(repo_rel)) return normalize_display_path(repo_rel);
        }
        return dir;
    }

    /** 默认仓库根 config/（示例 conf 与 instrs.txt 所在），PLOUTUS_CONFIG_DIR 可改。 */
    inline std::string config_dir()
    {
        return resolve_config_dir(getenv_or("PLOUTUS_CONFIG_DIR", "config"));
    }

    inline void warn_if_default_config_dir_unresolved()
    {
        if (std::getenv("PLOUTUS_CONFIG_DIR") != nullptr) return;
        namespace fs = boost::filesystem;
        const std::string raw = "config";
        if (fs::exists(fs::absolute(raw))) return;

        const auto resolved = config_dir();
        if (resolved != raw && path_is_usable_config_dir(resolved))
        {
            std::cerr << "note: default config dir resolved to " << resolved
                      << " (cwd is not repo root; set PLOUTUS_CONFIG_DIR for an explicit path)\n";
        }
    }

    /** 默认 src/examples/python/replayed_futures（与 ploutus_env.replay_dir() 一致），PLOUTUS_REPLAY_DIR 可改。 */
    inline std::string replay_dir()
    {
        const auto custom = getenv_or("PLOUTUS_REPLAY_DIR", "");
        if (!custom.empty()) return custom;
        return resolve_existing_path("src/examples/python/replayed_futures");
    }

    /** 本机日历日期 YYYYMMDD（与回放文件、CTP 交易日的写法一致） */
    inline std::string local_trading_day_yyyymmdd()
    {
        const auto now = std::chrono::system_clock::now();
        const std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_r(&t, &tm);
        char buf[16];
        std::strftime(buf, sizeof(buf), "%Y%m%d", &tm);
        return std::string(buf);
    }

    /** 没设 PLOUTUS_TRADING_DAY 时设成今天 */
    inline void ensure_trading_day_is_today()
    {
        if (std::getenv("PLOUTUS_TRADING_DAY") != nullptr) return;

        static const std::string today = local_trading_day_yyyymmdd();
        setenv("PLOUTUS_TRADING_DAY", today.c_str(), 0);
    }

    inline std::string trading_day()
    {
        return getenv_or("PLOUTUS_TRADING_DAY", "20161111");
    }

    inline std::string strategy_name()
    {
        return getenv_or("PLOUTUS_STRATEGY", "regression.smoke");
    }

    inline std::string tick_replay_file()
    {
        const auto day = trading_day();
        const auto custom = getenv_or("PLOUTUS_REPLAY_FILE", "");
        if (!custom.empty()) return custom;
        return replay_dir() + "/rb" + day + ".new";
    }

    inline std::string market_update_file()
    {
        const auto day = trading_day();
        const auto custom = getenv_or("PLOUTUS_MARKET_UPDATE_FILE", "");
        if (!custom.empty()) return custom;
        return replay_dir() + "/" + day + ".market_update";
    }

    /** replay.py 默认的 tick 文件（20161111.new）；PLOUTUS_REPLAY_FILE 可覆盖 */
    inline std::string legacy_tick_replay_file()
    {
        const auto custom = getenv_or("PLOUTUS_REPLAY_FILE", "");
        if (!custom.empty()) return custom;
        return replay_dir() + "/20161111.new";
    }

    inline std::string dump_contract()
    {
        return getenv_or("PLOUTUS_DUMP_CONTRACT", "cu1701");
    }

    /** 中间件 tick 落盘用的合约列表（与 amqmd.py / zmqmd.py 同一个文件） */
    inline std::string instrs_file()
    {
        const auto custom = getenv_or("PLOUTUS_INSTRS_FILE", "");
        if (!custom.empty()) return resolve_existing_path(custom);
        const auto from_config = config_dir() + "/instrs.txt";
        if (boost::filesystem::exists(from_config)) return normalize_display_path(boost::filesystem::path(from_config));
        const auto beside_exe = executable_dir() + "/instrs.txt";
        if (boost::filesystem::exists(beside_exe)) return normalize_display_path(boost::filesystem::path(beside_exe));
        return from_config;
    }

    inline std::vector<std::string> load_instrs(const std::string& path)
    {
        std::vector<std::string> out;
        std::ifstream in(path.c_str());
        if (!in) return out;
        std::string line;
        while (std::getline(in, line))
        {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            {
                line.pop_back();
            }
            size_t start = 0;
            while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
            {
                ++start;
            }

            if (start < line.size()) out.push_back(line.substr(start));
        }
        return out;
    }

    inline std::string session_start()
    {
        return getenv_or("PLOUTUS_SESSION_START", "09:00:00");
    }

    inline std::string session_end()
    {
        return getenv_or("PLOUTUS_SESSION_END", "15:00:00");
    }

    inline void load_signal_configs()
    {
        using conf::conf_t;
        const auto dir = config_dir();
        conf_t::reset("signal", utf8_to_wpath(dir + "/signals.conf"));
        conf_t::reset("symbol", utf8_to_wpath(dir + "/symbol_list.conf"));
    }

    inline void load_backtest_configs()
    {
        using conf::conf_t;
        const auto dir = config_dir();
        load_signal_configs();
        conf_t::reset("strategy", utf8_to_wpath(dir + "/strategy_info.conf"));
        conf_t::reset("risk", utf8_to_wpath(dir + "/risk.conf"));
    }

    /** model_dumper 需 strategy 条目含 symbol + model_type；默认用 fixtures 单模型 conf。 */
    inline void load_model_dumper_configs()
    {
        using conf::conf_t;
        load_signal_configs();
        const auto fixture = detect_repo_root() + "/src/examples/cpp/fixtures/model_dumper/strategy_info.conf";
        const auto strategy_path = resolve_existing_path(
            getenv_or("PLOUTUS_MODEL_DUMPER_STRATEGY_CONF", fixture));
        conf_t::reset("strategy", utf8_to_wpath(strategy_path));
        conf_t::reset("risk", utf8_to_wpath(config_dir() + "/risk.conf"));
    }

    inline void init_logging()
    {
        log::logger_t::reset("", log::logger_t::level_t::INFO);
    }

    inline void print_banner(const char* title)
    {
        warn_if_default_config_dir_unresolved();
        std::cout << "=== " << title << " ===\n";
        std::cout << "strategy     : " << strategy_name() << "\n";
        std::cout << "trading day  : " << trading_day() << "\n";
        std::cout << "config dir   : " << config_dir() << "\n";
    }

    /**
     * 实盘类入口的策略引擎配置：默认每个策略一个事件线程（见 strategy_engine_t）。环境变量：
     *   PLOUTUS_STRATEGY_THREAD  1（默认）开引擎；0 不开，消息在 Ss / Ts 线程上直接处理
     *   PLOUTUS_STRATEGY_WAIT    blocking（默认）/ phased / yielding / busy_spin
     *   PLOUTUS_STRATEGY_CPU     第一个策略事件线程绑的核，第 index 个策略绑 CPU+index；不设不绑
     * @param index 本进程里第几个策略（从 0 起），只用来错开绑核
     */
    inline pricer::strategy::strategy_engine_config_t strategy_engine_from_env(const int index)
    {
        pricer::strategy::strategy_engine_config_t config;
        config.threaded = getenv_or("PLOUTUS_STRATEGY_THREAD", "1") != "0";
        config.wait = pricer::strategy::strategy_engine_config_t::wait_from_string(getenv_or("PLOUTUS_STRATEGY_WAIT", ""));
        const auto cpu = getenv_or("PLOUTUS_STRATEGY_CPU", "");
        if (!cpu.empty()) config.cpu = std::stoi(cpu) + index;

        return config;
    }

    /**
     * 实盘类入口的告警出口：默认只写日志（alert_center_t 自带）；设了 PLOUTUS_ALERT_FILE 时再把每条告警追加一行 JSON
     * 到该文件，给外部监控程序 tail。打不开时打印原因并返回 false（告警仍写日志）。
     */
    inline bool install_alert_file_from_env()
    {
        const auto path = getenv_or("PLOUTUS_ALERT_FILE", "");
        if (path.empty()) return true;

        try
        {
            monitor::alert_center_t::instance().add_sink(std::make_shared<monitor::jsonl_alert_sink_t>(path));
            std::cout << "alert file     : " << path << "\n";
            return true;
        }
        catch (const std::exception& e)
        {
            std::cerr << "alert file not used: " << e.what() << "\n";
            return false;
        }
    }

    } // namespace examples
} // namespace ploutus

#endif
