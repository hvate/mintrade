/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_ctp_config — demo_ctp_live 等 CTP 入口的连接配置（代码里不写账号密码）。
 *
 * 查找顺序：
 *   1. PLOUTUS_CTP_CONFIG — 账户 JSON 文件（格式见 config/ctp_config.example.json）。
 *      文件里有密码：必须 chmod 600（组和其他用户没有任何权限），否则拒绝读取。
 *   2. 环境变量（见 load_ctp_config）
 *
 * 多个交易账户：run.accounts 列出每个账户用哪个 td 条目、跑哪些策略、用哪份风控文件
 * （见 config/ctp_config.multi.example.json）；没有 run.accounts 时只用 run.td_exchange 一个账户。
 */
#ifndef PLOUTUS_EXAMPLES_DEMO_CTP_CONFIG_HPP
#define PLOUTUS_EXAMPLES_DEMO_CTP_CONFIG_HPP

#include "demo_common.hpp"

#include <ploutus/json/json.h>

#include <sys/stat.h>

#include <cstdio>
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

    inline bool read_json_file(const std::string& path, ploutus::json::document_t& doc, std::string& err)
    {
        if (!check_private_file(path, err)) return false;

        if (!doc.parse_file(path))
        {
            err = "cannot read config file " + path + ": " + doc.error();
            return false;
        }
        return true;
    }

    inline bool fill_endpoint_from_json(const ploutus::json::result_t& node, ctp_endpoint_t& ep, std::string& err)
    {
        namespace json = ploutus::json;
        if (!json::is_object(node))
        {
            err = "exchange entry is not an object";
            return false;
        }

        const auto type = json::as_string(node["type"]);
        if (!type.empty() && type != "ctp")
        {
            err = "exchange type is not ctp: " + type;
            return false;
        }

        ep.ip = json::as_string(node["ip"]);
        ep.broker = json::as_string(node["broker"]);
        ep.user = json::as_string(node["user"]);
        ep.password = json::as_string(node["password"]);
        ep.appid = json::as_string(node["appid"]);
        ep.authcode = json::as_string(node["authcode"]);
        ep.flow_path = json::as_string(node["flow_path"]);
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
    inline bool parse_ctp_account(const ploutus::json::element_t& node, const ploutus::json::element_t& exchanges, ctp_account_t& account, std::string& err)
    {
        namespace json = ploutus::json;
        if (!json::is_object(node) || !json::is_string(node["td_exchange"]) || json::as_string(node["td_exchange"]).empty())
        {
            err = "each run.accounts entry needs a \"td_exchange\" name";
            return false;
        }

        account.name = json::as_string(node["td_exchange"]);
        if (!json::has(exchanges, account.name))
        {
            err = "exchanges." + account.name + " not found";
            return false;
        }

        if (!fill_endpoint_from_json(exchanges[account.name], account.td, err))
        {
            err = "td " + account.name + ": " + err;
            return false;
        }

        if (json::has(node, "strategies"))
        {
            const json::result_t list = node["strategies"];
            if (!json::is_array(list))
            {
                err = "account " + account.name + ": \"strategies\" is not an array";
                return false;
            }

            for (const auto& item : json::items(list))
            {
                if (!json::is_string(item) || json::as_string(item).empty())
                {
                    err = "account " + account.name + ": \"strategies\" holds an empty or non-string name";
                    return false;
                }
                account.strategies.push_back(json::as_string(item));
            }
        }

        if (json::has(node, "risk_conf"))
        {
            if (!json::is_string(node["risk_conf"]))
            {
                err = "account " + account.name + ": \"risk_conf\" is not a string";
                return false;
            }
            account.risk_conf = json::as_string(node["risk_conf"]);
        }
        return true;
    }

    inline bool load_ctp_config_from_json(const std::string& path, ctp_runtime_config_t& out, std::string& err)
    {
        namespace json = ploutus::json;
        json::document_t doc;
        if (!read_json_file(path, doc, err)) return false;

        const json::element_t root = doc.root();
        if (!json::is_object(root["exchanges"]))
        {
            err = "config missing top-level \"exchanges\" object";
            return false;
        }

        const auto md_key = getenv_or("PLOUTUS_CTP_MD_KEY", "");
        const auto td_key = getenv_or("PLOUTUS_CTP_TD_KEY", "");
        std::string md_name = md_key;
        std::string td_name = td_key;
        bool use_accounts = false;
        json::result_t accounts;

        const json::result_t run = root["run"];
        if (json::is_object(run))
        {
            if (md_name.empty() && json::has(run, "md_exchange")) md_name = json::as_string(run["md_exchange"]);

            if (td_name.empty() && json::has(run, "td_exchange")) td_name = json::as_string(run["td_exchange"]);

            // PLOUTUS_CTP_TD_KEY 设了就只用它这一个账户
            if (td_key.empty() && json::has(run, "accounts"))
            {
                use_accounts = true;
                accounts = run["accounts"];
            }
        }

        if (md_name.empty()) md_name = "md_ctp";

        if (td_name.empty()) td_name = "td_ctp";

        const json::element_t exchanges = root["exchanges"].value_unsafe();   // 上面已确认是对象
        if (!json::has(exchanges, md_name))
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
        if (use_accounts)
        {
            if (!json::is_array(accounts) || json::size(accounts) == 0)
            {
                err = "run.accounts must be a non-empty array";
                return false;
            }

            for (const auto& node : json::items(accounts))
            {
                ctp_account_t account;
                if (!parse_ctp_account(node, exchanges, account, err)) return false;

                out.accounts.push_back(std::move(account));
            }
        }
        else
        {
            if (!json::has(exchanges, td_name))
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
        namespace json = ploutus::json;
        json::document_t doc;
        if (!read_json_file(path, doc, err)) return false;

        const json::element_t root = doc.root();
        if (!json::is_object(root["exchanges"]))
        {
            err = "config missing top-level \"exchanges\" object";
            return false;
        }

        const auto md_key = getenv_or("PLOUTUS_CTP_MD_KEY", "");
        std::string md_name = md_key;
        const json::result_t run = root["run"];
        if (md_name.empty() && json::is_object(run) && json::has(run, "md_exchange")) md_name = json::as_string(run["md_exchange"]);

        if (md_name.empty()) md_name = "md_ctp";

        const json::element_t exchanges = root["exchanges"].value_unsafe();   // 上面已确认是对象
        if (!json::has(exchanges, md_name))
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

    /** 只读行情用的 CTP 配置（amqsvr / 行情发布进程） */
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
