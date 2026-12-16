/*
 * 2026 Hvate
 * All rights reserved.
 *
 * conf_parser_t 实现 — 各类型参数的读取。
 */

#include "conf/conf_t.h"
#include "conf_parser_t.h"

using ploutus::conf::conf_t;
using namespace ploutus::utils;
namespace json = ploutus::json;

static json::result_t _get_conf_json(const std::string& conf, const std::string& key)
{
    return conf_t::get(conf)[key];
}

bool conf_parser_t::has_param(const std::string& conf, const std::string& key, const std::string& param)
{
    return json::has(_get_conf_json(conf, key), param);
}

double conf_parser_t::get_double_param(const std::string& conf, const std::string& key, const std::string& param)
{
    if (has_param(conf, key, param)) return json::as_double(_get_conf_json(conf, key)[param]);
    return 0.0;
}

int conf_parser_t::get_int_param(const std::string& conf, const std::string& key, const std::string& param)
{
    if (has_param(conf, key, param)) return json::as_int(_get_conf_json(conf, key)[param]);
    return 0;
}

uint64_t conf_parser_t::get_uint64_param(const std::string& conf, const std::string& key, const std::string& param)
{
    if (has_param(conf, key, param)) return json::as_uint64(_get_conf_json(conf, key)[param]);
    return 0L;
}

std::string conf_parser_t::get_string_param(const std::string& conf, const std::string& key, const std::string& param)
{
    if (has_param(conf, key, param)) return json::as_string(_get_conf_json(conf, key)[param]);
    return "";
}

std::vector<std::string> conf_parser_t::get_vec_param(const std::string& conf, const std::string& key, const std::string& param)
{
    std::vector<std::string> result;
    if (!has_param(conf, key, param)) return result;

    for (const auto& item : json::items(_get_conf_json(conf, key)[param])) result.push_back(json::as_string(item));
    return result;
}

std::map<std::string, double> conf_parser_t::get_map_param(const std::string& conf, const std::string& key, const std::string& param)
{
    std::map<std::string, double> result;
    if (!has_param(conf, key, param)) return result;

    const json::result_t table = _get_conf_json(conf, key)[param];
    for (const auto& name : json::member_names(table)) result[name] = json::as_double(table[name]);
    return result;
}
