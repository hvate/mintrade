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
 */
#ifndef PLOUTUS_EXAMPLES_DEMO_CTP_CONFIG_HPP
#define PLOUTUS_EXAMPLES_DEMO_CTP_CONFIG_HPP

#include "demo_common.hpp"

#include <json/json.h>

#include <sys/stat.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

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
    };

    struct ctp_runtime_config_t
    {
        ctp_endpoint_t md;
        ctp_endpoint_t td;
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
        if (!check_private_file(path, err))
        {
            return false;
        }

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
        if (ep.ip.empty() || ep.broker.empty() || ep.user.empty() || ep.password.empty())
        {
            err = "exchange entry missing ip/broker/user/password";
            return false;
        }
        return true;
    }

    inline bool load_ctp_config_from_json(const std::string& path, ctp_runtime_config_t& out, std::string& err)
    {
        Json::Value root;
        if (!read_json_file(path, root, err))
        {
            return false;
        }

        if (!root.isMember("exchanges") || !root["exchanges"].isObject())
        {
            err = "config missing top-level \"exchanges\" object";
            return false;
        }

        const auto md_key = getenv_or("PLOUTUS_CTP_MD_KEY", "");
        const auto td_key = getenv_or("PLOUTUS_CTP_TD_KEY", "");
        std::string md_name = md_key;
        std::string td_name = td_key;

        if (root.isMember("run") && root["run"].isObject())
        {
            const auto& run = root["run"];
            if (md_name.empty() && run.isMember("md_exchange"))
            {
                md_name = run["md_exchange"].asString();
            }

            if (td_name.empty() && run.isMember("td_exchange"))
            {
                td_name = run["td_exchange"].asString();
            }
        }

        if (md_name.empty())
        {
            md_name = "md_ctp";
        }

        if (td_name.empty())
        {
            td_name = "td_ctp";
        }

        const auto& exchanges = root["exchanges"];
        if (!exchanges.isMember(md_name))
        {
            err = "exchanges." + md_name + " not found";
            return false;
        }

        if (!exchanges.isMember(td_name))
        {
            err = "exchanges." + td_name + " not found";
            return false;
        }

        if (!fill_endpoint_from_json(exchanges[md_name], out.md, err))
        {
            err = "md " + md_name + ": " + err;
            return false;
        }

        if (!fill_endpoint_from_json(exchanges[td_name], out.td, err))
        {
            err = "td " + td_name + ": " + err;
            return false;
        }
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
        if (!config_path.empty())
        {
            return load_ctp_config_from_json(config_path, out, err);
        }

        if (!fill_endpoint_from_env("PLOUTUS_CTP_MD_", out.md, err))
        {
            return false;
        }

        if (!fill_endpoint_from_env("PLOUTUS_CTP_TD_", out.td, err))
        {
            return false;
        }

        if (out.td.appid.empty())
        {
            out.td.appid = getenv_or("PLOUTUS_CTP_APPID", "");
        }

        if (out.td.authcode.empty())
        {
            out.td.authcode = getenv_or("PLOUTUS_CTP_AUTHCODE", "");
        }
        return true;
    }

    inline bool load_ctp_md_config_from_json(const std::string& path, ctp_endpoint_t& out, std::string& err)
    {
        Json::Value root;
        if (!read_json_file(path, root, err))
        {
            return false;
        }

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
            if (md_name.empty() && run.isMember("md_exchange"))
            {
                md_name = run["md_exchange"].asString();
            }
        }

        if (md_name.empty())
        {
            md_name = "md_ctp";
        }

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
        if (!config_path.empty())
        {
            return load_ctp_md_config_from_json(config_path, out, err);
        }

        return fill_endpoint_from_env("PLOUTUS_CTP_MD_", out, err);
    }

    inline void print_ctp_md_config_summary(const ctp_endpoint_t& md)
    {
        std::cout << "md front       : " << md.ip << "\n";
        std::cout << "md broker/user : " << md.broker << " / " << md.user << "\n";
    }

    inline void print_ctp_config_summary(const ctp_runtime_config_t& cfg)
    {
        print_ctp_md_config_summary(cfg.md);
        std::cout << "td front       : " << cfg.td.ip << "\n";
        std::cout << "td broker/user : " << cfg.td.broker << " / " << cfg.td.user << "\n";
        if (!cfg.td.appid.empty())
        {
            std::cout << "td appid       : " << cfg.td.appid << "\n";
        }
    }

    } // namespace examples
} // namespace ploutus

#endif
