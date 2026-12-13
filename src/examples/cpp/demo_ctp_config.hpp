/*
 * 2026 Hvate
 * All rights reserved.
 *
 * CTP connection settings for demo_ctp_live (no hardcoded credentials).
 *
 * Resolution order:
 *   1. PLOUTUS_CTP_CONFIG — accounts JSON file (layout of config/ctp_config.example.json).
 *      The file holds passwords: it must be chmod 600 (no group/other access) or loading fails.
 *   2. Environment variables (see load_ctp_config)
 *
 * 多个交易账户：run.accounts 列出每个账户用哪个 td 条目、跑哪些策略、用哪份风控文件
 * （见 config/ctp_config.multi.example.json）；没有 run.accounts 时只用 run.td_exchange 一个账户。
 */
#ifndef PLOUTUS_EXAMPLES_DEMO_CTP_CONFIG_HPP
#define PLOUTUS_EXAMPLES_DEMO_CTP_CONFIG_HPP

#include "demo_common.hpp"

#include <json/json.h>

#include <sys/stat.h>

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace ploutus
{
    namespace examples
    {
    struct ctp_endpoint_t
    {
        std::string ip;
        std::string broker;
        std::string user;
        std::string password;
        std::string appid;
        std::string authcode;
        std::string flow_path;   // 交易流文件目录（只对 td 有用）；空 = ctp_flow/td_<经纪商>_<账户>/
    };

    /** 一个交易账户：用哪个 td 条目、跑哪些策略、用哪份风控文件。 */
    struct ctp_account_t
    {
        std::string name;                     // exchanges 里 td 条目的名字
        ctp_endpoint_t td;
        std::vector<std::string> strategies;  // 空 = PLOUTUS_STRATEGY（默认 regression.smoke），只有一个账户时才允许
        std::string risk_conf;                // 空 = 全局 risk.conf，只有一个账户时才允许；相对路径相对配置目录
    };

    struct ctp_runtime_config_t
    {
        ctp_endpoint_t md;
        ctp_endpoint_t td;                    // 第一个账户的 td（只用一个账户的入口用它）
        std::vector<ctp_account_t> accounts;  // 至少一个
    };

    /** 账号文件里有密码：组或其他用户有任何权限时拒绝读取，要求 chmod 600。 */
    inline bool check_private_file(const std::string& path, std::string& err)
    {
        struct stat st;
        if (::stat(path.c_str(), &st) != 0)
        {
            err = "cannot open config file: " + path;
            return false;
        }

        const auto exposed = st.st_mode & (S_IRWXG | S_IRWXO);
        if (exposed != 0)
        {
            char mode[8];
            std::snprintf(mode, sizeof(mode), "%03o", static_cast<unsigned>(st.st_mode & 0777));
            err = "config file " + path + " has mode " + mode + ": group or others can read the passwords; run chmod 600 " + path;
            return false;
        }
        return true;
    }

    inline bool read_json_file(const std::string& path, Json::Value& root, std::string& err)
    {
        if (!check_private_file(path, err)) return false;

        std::ifstream ifs(path.c_str());
        if (!ifs)
        {
            err = "cannot open config file: " + path;
            return false;
        }
        Json::CharReaderBuilder builder;
        std::string parse_err;
        if (!Json::parseFromStream(builder, ifs, &root, &parse_err))
        {
            err = "JSON parse error in " + path + ": " + parse_err;
            return false;
        }
        return true;
    }

    inline bool fill_endpoint_from_json(const Json::Value& node, ctp_endpoint_t& ep, std::string& err)
    {
        if (!node.isObject())
        {
            err = "exchange entry is not an object";
            return false;
        }

        const auto type = node.get("type", "").asString();
        if (!type.empty() && type != "ctp")
        {
            err = "exchange type is not ctp: " + type;
            return false;
        }

        ep.ip = node.get("ip", "").asString();
        ep.broker = node.get("broker", "").asString();
        ep.user = node.get("user", "").asString();
        ep.password = node.get("password", "").asString();
        ep.appid = node.get("appid", "").asString();
        ep.authcode = node.get("authcode", "").asString();
        ep.flow_path = node.get("flow_path", "").asString();
        if (ep.ip.empty() || ep.broker.empty() || ep.user.empty() || ep.password.empty())
        {
            err = "exchange entry missing ip/broker/user/password";
            return false;
        }
        return true;
    }

    /**
     * 账户之间不能冲突：td 条目、经纪商 + 账户、指定的流文件目录、风控文件、策略名都只能出现一次；
     * 不止一个账户时每个账户都要写 strategies 和 risk_conf（限额和启动持仓是按账户的，不能共用全局 risk.conf）。
     * 错误信息只带条目名，不带账户号。
     */
    inline bool check_ctp_accounts(const std::vector<ctp_account_t>& accounts, std::string& err)
    {
        if (accounts.empty())
        {
            err = "no td account configured";
            return false;
        }

        const auto trim_slash = [](std::string path) {
            while (path.size() > 1 && path.back() == '/') path.pop_back();
            return path;
        };

        std::set<std::string> names;
        std::set<std::pair<std::string, std::string>> logins;
        std::set<std::string> flow_paths;
        std::set<std::string> risk_confs;
        std::set<std::string> strategies;
        for (const auto& account : accounts)
        {
            if (!names.insert(account.name).second)
            {
                err = "td " + account.name + " is listed twice in run.accounts";
                return false;
            }

            if (!logins.insert({ account.td.broker, account.td.user }).second)
            {
                err = "td " + account.name + " uses the same broker/user as another account";
                return false;
            }

            if (!account.td.flow_path.empty() && !flow_paths.insert(trim_slash(account.td.flow_path)).second)
            {
                err = "td " + account.name + " uses the same flow_path as another account";
                return false;
            }

            if (accounts.size() > 1 && (account.strategies.empty() || account.risk_conf.empty()))
            {
                err = "account " + account.name + ": with more than one account, each needs its own \"strategies\" and \"risk_conf\"";
                return false;
            }

            if (!account.risk_conf.empty() && !risk_confs.insert(account.risk_conf).second)
            {
                err = "account " + account.name + ": risk_conf " + account.risk_conf + " is shared with another account";
                return false;
            }

            for (const auto& strategy : account.strategies)
            {
                if (!strategies.insert(strategy).second)
                {
                    err = "strategy " + strategy + " is listed twice (each strategy runs on one account)";
                    return false;
                }
            }
        }
        return true;
    }

    /** 读 run.accounts 里的一项：td_exchange（必填）、strategies（字符串数组）、risk_conf（字符串）。 */
    inline bool parse_ctp_account(const Json::Value& node, const Json::Value& exchanges, ctp_account_t& account, std::string& err)
    {
        if (!node.isObject() || !node.isMember("td_exchange") || !node["td_exchange"].isString() || node["td_exchange"].asString().empty())
        {
            err = "each run.accounts entry needs a \"td_exchange\" name";
            return false;
        }

        account.name = node["td_exchange"].asString();
        if (!exchanges.isMember(account.name))
        {
            err = "exchanges." + account.name + " not found";
            return false;
        }

        if (!fill_endpoint_from_json(exchanges[account.name], account.td, err))
        {
            err = "td " + account.name + ": " + err;
            return false;
        }

        if (node.isMember("strategies"))
        {
            const auto& list = node["strategies"];
            if (!list.isArray())
            {
                err = "account " + account.name + ": \"strategies\" is not an array";
                return false;
            }

            for (const auto& item : list)
            {
                if (!item.isString() || item.asString().empty())
                {
                    err = "account " + account.name + ": \"strategies\" holds an empty or non-string name";
                    return false;
                }
                account.strategies.push_back(item.asString());
            }
        }

        if (node.isMember("risk_conf"))
        {
            if (!node["risk_conf"].isString())
            {
                err = "account " + account.name + ": \"risk_conf\" is not a string";
                return false;
            }
            account.risk_conf = node["risk_conf"].asString();
        }
        return true;
    }

    inline bool load_ctp_config_from_json(const std::string& path, ctp_runtime_config_t& out, std::string& err)
    {
        Json::Value root;
        if (!read_json_file(path, root, err)) return false;

        if (!root.isMember("exchanges") || !root["exchanges"].isObject())
        {
            err = "config missing top-level \"exchanges\" object";
            return false;
        }

        const auto md_key = getenv_or("PLOUTUS_CTP_MD_KEY", "");
        const auto td_key = getenv_or("PLOUTUS_CTP_TD_KEY", "");
        std::string md_name = md_key;
        std::string td_name = td_key;
        const Json::Value* accounts = nullptr;

        if (root.isMember("run") && root["run"].isObject())
        {
            const auto& run = root["run"];
            if (md_name.empty() && run.isMember("md_exchange")) md_name = run["md_exchange"].asString();

            if (td_name.empty() && run.isMember("td_exchange")) td_name = run["td_exchange"].asString();

            // PLOUTUS_CTP_TD_KEY 设了就只用它这一个账户
            if (td_key.empty() && run.isMember("accounts")) accounts = &run["accounts"];
        }

        if (md_name.empty()) md_name = "md_ctp";

        if (td_name.empty()) td_name = "td_ctp";

        const auto& exchanges = root["exchanges"];
        if (!exchanges.isMember(md_name))
        {
            err = "exchanges." + md_name + " not found";
            return false;
        }

        if (!fill_endpoint_from_json(exchanges[md_name], out.md, err))
        {
            err = "md " + md_name + ": " + err;
            return false;
        }

        out.accounts.clear();
        if (accounts)
        {
            if (!accounts->isArray() || accounts->empty())
            {
                err = "run.accounts must be a non-empty array";
                return false;
            }

            for (const auto& node : *accounts)
            {
                ctp_account_t account;
                if (!parse_ctp_account(node, exchanges, account, err)) return false;

                out.accounts.push_back(std::move(account));
            }
        }
        else
        {
            if (!exchanges.isMember(td_name))
            {
                err = "exchanges." + td_name + " not found";
                return false;
            }

            ctp_account_t account;
            account.name = td_name;
            if (!fill_endpoint_from_json(exchanges[td_name], account.td, err))
            {
                err = "td " + td_name + ": " + err;
                return false;
            }
            out.accounts.push_back(std::move(account));
        }

        if (!check_ctp_accounts(out.accounts, err)) return false;

        out.td = out.accounts.front().td;
        return true;
    }

    inline bool fill_endpoint_from_env(const char* prefix, ctp_endpoint_t& ep, std::string& err)
    {
        const std::string p(prefix);
        const std::string key_ip = p + "IP";
        const std::string key_broker = p + "BROKER";
        const std::string key_user = p + "USER";
        const std::string key_password = p + "PASSWORD";
        const std::string key_appid = p + "APPID";
        const std::string key_authcode = p + "AUTHCODE";
        ep.ip = getenv_or(key_ip.c_str(), "");
        ep.broker = getenv_or(key_broker.c_str(), "");
        ep.user = getenv_or(key_user.c_str(), "");
        ep.password = getenv_or(key_password.c_str(), "");
        ep.appid = getenv_or(key_appid.c_str(), "");
        ep.authcode = getenv_or(key_authcode.c_str(), "");
        if (ep.ip.empty() || ep.broker.empty() || ep.user.empty() || ep.password.empty())
        {
            err = std::string(prefix) + "IP/BROKER/USER/PASSWORD required";
            return false;
        }
        return true;
    }

    inline bool load_ctp_config(ctp_runtime_config_t& out, std::string& err)
    {
        const auto config_path = getenv_or("PLOUTUS_CTP_CONFIG", "");
        if (!config_path.empty()) return load_ctp_config_from_json(config_path, out, err);

        if (!fill_endpoint_from_env("PLOUTUS_CTP_MD_", out.md, err)) return false;

        if (!fill_endpoint_from_env("PLOUTUS_CTP_TD_", out.td, err)) return false;

        if (out.td.appid.empty()) out.td.appid = getenv_or("PLOUTUS_CTP_APPID", "");

        if (out.td.authcode.empty()) out.td.authcode = getenv_or("PLOUTUS_CTP_AUTHCODE", "");

        out.td.flow_path = getenv_or("PLOUTUS_CTP_TD_FLOW_PATH", "");
        out.accounts.assign(1, ctp_account_t{ "env", out.td, {}, std::string() });
        return true;
    }

    inline bool load_ctp_md_config_from_json(const std::string& path, ctp_endpoint_t& out, std::string& err)
    {
        Json::Value root;
        if (!read_json_file(path, root, err)) return false;

        if (!root.isMember("exchanges") || !root["exchanges"].isObject())
        {
            err = "config missing top-level \"exchanges\" object";
            return false;
        }

        const auto md_key = getenv_or("PLOUTUS_CTP_MD_KEY", "");
        std::string md_name = md_key;
        if (root.isMember("run") && root["run"].isObject())
        {
            const auto& run = root["run"];
            if (md_name.empty() && run.isMember("md_exchange")) md_name = run["md_exchange"].asString();
        }

        if (md_name.empty()) md_name = "md_ctp";

        const auto& exchanges = root["exchanges"];
        if (!exchanges.isMember(md_name))
        {
            err = "exchanges." + md_name + " not found";
            return false;
        }

        if (!fill_endpoint_from_json(exchanges[md_name], out, err))
        {
            err = "md " + md_name + ": " + err;
            return false;
        }
        return true;
    }

    /** Md-only CTP settings (amqsvr / market-data publisher). */
    inline bool load_ctp_md_config(ctp_endpoint_t& out, std::string& err)
    {
        const auto config_path = getenv_or("PLOUTUS_CTP_CONFIG", "");
        if (!config_path.empty()) return load_ctp_md_config_from_json(config_path, out, err);

        return fill_endpoint_from_env("PLOUTUS_CTP_MD_", out, err);
    }

    inline void print_ctp_md_config_summary(const ctp_endpoint_t& md)
    {
        std::cout << "md front       : " << md.ip << "\n";
        std::cout << "md broker/user : " << md.broker << " / " << md.user << "\n";
    }

    inline void print_ctp_td_summary(const ctp_endpoint_t& td)
    {
        std::cout << "td front       : " << td.ip << "\n";
        std::cout << "td broker/user : " << td.broker << " / " << td.user << "\n";
        if (!td.appid.empty()) std::cout << "td appid       : " << td.appid << "\n";

        if (!td.flow_path.empty()) std::cout << "td flow path   : " << td.flow_path << "\n";
    }

    inline void print_ctp_config_summary(const ctp_runtime_config_t& cfg)
    {
        print_ctp_md_config_summary(cfg.md);
        if (cfg.accounts.size() <= 1)
        {
            print_ctp_td_summary(cfg.td);
            return;
        }

        for (const auto& account : cfg.accounts)
        {
            std::cout << "--- account " << account.name << " ---\n";
            print_ctp_td_summary(account.td);
            std::cout << "risk conf      : " << account.risk_conf << "\n";
            std::cout << "strategies     :";
            for (const auto& strategy : account.strategies)
            {
                std::cout << " " << strategy;
            }
            std::cout << "\n";
        }
    }

    } // namespace examples
} // namespace ploutus

#endif
