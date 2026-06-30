/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — 只读校验 signals.conf 与 symbol_list.conf（不启动 Ss）。
 *
 * 对应 src/examples/python/list_signals_conf.py；用于改 conf 或接入 Ss 前检查 port/dep。
 */

#include "demo_common.hpp"

#include <ploutus/conf/conf_t.h>
#include <ploutus/utils/signal_parser_t.h>
#include <ploutus/utils/symbol_parser_t.h>

#include <algorithm>
#include <set>
#include <vector>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::conf::conf_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;

namespace
{
    const char * const kSupportedVar[] = {
        "bv", "rel", "return", "tv", "vi", "wd", "dv", "ov", "do", "ts", "bd", "bo"
    };

    bool is_supported_var(const std::string & var)
    {
        for (const char * v : kSupportedVar)
        {
            if (var == v)
            {
                return true;
            }
        }
        return false;
    }

    std::set<std::string> symbol_ports()
    {
        std::set<std::string> ports;
        const auto root = conf_t::json_t(conf_t::get("symbol"));
        for (const auto & name : root.getMemberNames())
        {
            ports.insert(name);
        }
        return ports;
    }

    std::string contract_for_port(const std::string & port)
    {
        if (!symbol_parser_t::has_contract(port))
        {
            return "";
        }

        return symbol_parser_t::get_contract(port);
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: list / validate signals.conf");

    const auto signal_path = config_dir() + "/signals.conf";
    const auto symbol_path = config_dir() + "/symbol_list.conf";
    std::cout << "signals.conf : " << signal_path << "\n";
    std::cout << "symbol_list  : " << symbol_path << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(signal_path)))
    {
        std::cerr << "ERROR: missing signals.conf\n";
        return 1;
    }

    if (!boost::filesystem::exists(boost::filesystem::path(symbol_path)))
    {
        std::cerr << "ERROR: missing symbol_list.conf\n";
        return 1;
    }

    load_signal_configs();
    const auto ports = symbol_ports();
    const auto root = conf_t::json_t(conf_t::get("signal"));
    if (!root.isObject())
    {
        std::cerr << "ERROR: signals.conf must be a JSON object\n";
        return 1;
    }

    std::vector<std::string> keys = root.getMemberNames();
    std::sort(keys.begin(), keys.end());

    int ok = 0;
    int bad = 0;
    for (const auto & key : keys)
    {
        const auto & spec = root[key];
        if (!spec.isObject())
        {
            std::cout << "[INVALID] " << key << " — entry is not an object\n";
            ++bad;
            continue;
        }

        std::vector<std::string> problems;
        if (!spec.isMember("port"))
        {
            problems.push_back("missing field: port");
        }

        if (!spec.isMember("var"))
        {
            problems.push_back("missing field: var");
        }

        const std::string var = spec.get("var", "").asString();
        const std::string port = spec.get("port", "").asString();
        const std::string dep = spec.get("dep", "").asString();

        if (!var.empty() && !is_supported_var(var))
        {
            problems.push_back("unknown var=" + var);
        }

        if (!port.empty() && ports.count(port) == 0)
        {
            problems.push_back("port " + port + " not in symbol_list.conf");
        }
        else if (!port.empty() && contract_for_port(port).empty())
        {
            problems.push_back("port " + port + " has no contract");
        }

        if (!dep.empty() && ports.count(dep) == 0)
        {
            problems.push_back("dep " + dep + " not in symbol_list.conf");
        }

        const std::string contract = port.empty() ? "?" : contract_for_port(port);
        const std::string dep_contract = dep.empty() ? "" : contract_for_port(dep);

        std::vector<std::string> extra;
        if (spec.isMember("len"))
        {
            extra.push_back("len=" + std::to_string(spec["len"].asInt()) + "s");
        }

        if (spec.isMember("calc") && spec["calc"].isString())
        {
            extra.push_back("calc=" + spec["calc"].asString());
        }

        if (spec.isMember("mode") && spec["mode"].isString())
        {
            extra.push_back("mode=" + spec["mode"].asString());
        }

        const bool parser_ok = problems.empty() && signal_parser_t::is_valid(key);
        if (problems.empty() && !parser_ok)
        {
            problems.push_back("signal_parser_t::is_valid failed");
        }

        const char * tag = problems.empty() ? "OK" : "INVALID";
        std::cout << "[" << tag << "] " << key << "  var=" << var << " port=" << port << "->" << contract;
        if (!dep.empty())
        {
            std::cout << " dep=" << dep << "->" << (dep_contract.empty() ? "?" : dep_contract);
        }

        if (!extra.empty())
        {
            std::cout << "  (";
            for (std::size_t i = 0; i < extra.size(); ++i)
            {
                if (i > 0)
                {
                    std::cout << ", ";
                }
                std::cout << extra[i];
            }
            std::cout << ")";
        }
        std::cout << "\n";

        if (!problems.empty())
        {
            for (const auto & p : problems)
            {
                std::cout << "          " << p << "\n";
            }
            ++bad;
        }
        else
        {
            ++ok;
        }
    }

    std::cout << "---\n";
    std::cout << "signals: " << ok << " ok, " << bad << " invalid (total " << keys.size() << ")\n";
    std::cout << "symbol ports:";
    for (const auto & p : ports)
    {
        std::cout << " " << p;
    }
    std::cout << "\n";

    return bad > 0 ? 1 : 0;
}
