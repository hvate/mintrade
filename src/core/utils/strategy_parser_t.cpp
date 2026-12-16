/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_parser_t 实现 — 参数查找（自身 → group）与各类型读取。
 */

#include "conf/conf_t.h"
#include "strategy_parser_t.h"
#include "ploutus/log/logger_t.h"

#include <cmath>
#include <vector>
#include <stdexcept>

using ploutus::conf::conf_t;
using namespace ploutus::utils;
namespace json = ploutus::json;

static json::result_t _get_strategy_json(const std::string& strategy)
{
    return conf_t::get("strategy")[strategy];
}

static std::vector<std::string> _groups_of(const std::string& strategy)
{
    std::vector<std::string> result;
    const json::result_t self = _get_strategy_json(strategy);
    if (!json::has(self, "group")) return result;

    for (const auto& group : json::items(self["group"])) result.push_back(json::as_string(group));
    return result;
}

// 先找策略自身，再按 group 的顺序找；自身没有时打 WARN。找到时 value 指向该参数
static bool _find_param(const std::string& strategy, const std::string& param, json::result_t& value)
{
    const json::result_t self = _get_strategy_json(strategy);
    if (json::has(self, param))
    {
        value = self[param];
        return true;
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    for (const auto& group : _groups_of(strategy))
    {
        const json::result_t inherited = _get_strategy_json(group);
        if (!json::has(inherited, param)) continue;

        value = inherited[param];
        return true;
    }
    return false;
}

std::vector<std::string> strategy_parser_t::get_all_strategy()
{
    return json::member_names(conf_t::json_t(conf_t::get("strategy")));
}

bool strategy_parser_t::has_param(const std::string& strategy, const std::string& param)
{
    return json::has(_get_strategy_json(strategy), param);
}

std::vector<std::string> strategy_parser_t::_get_groups(const std::string& strategy)
{
    return _groups_of(strategy);
}

bool strategy_parser_t::_has_inherited(const std::string& strategy, const std::string& param)
{
    for (const auto& group : _get_groups(strategy))
    {
        if (json::has(_get_strategy_json(group), param)) return true;
    }
    return false;
}

void strategy_parser_t::require_param(const std::string& strategy, const std::string& param)
{
    if (has_param(strategy, param) || _has_inherited(strategy, param)) return;

    PLOUTUS_LOGE("[strategy_parser] required param '{}' missing in strategy '{}' (and its groups)", param, strategy);
    throw std::runtime_error("strategy_parser: required param '" + param + "' missing in strategy '" + strategy + "'");
}

double strategy_parser_t::get_double_param(const std::string& strategy, const std::string& param)
{
    json::result_t value;
    if (_find_param(strategy, param, value)) return json::as_double(value);

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return NAN;
}

int strategy_parser_t::get_int_param(const std::string& strategy, const std::string& param)
{
    json::result_t value;
    if (_find_param(strategy, param, value)) return json::as_int(value);

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return 0;
}

uint64_t strategy_parser_t::get_uint64_param(const std::string& strategy, const std::string& param)
{
    json::result_t value;
    if (_find_param(strategy, param, value)) return json::as_uint64(value);

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return 0L;
}

std::string strategy_parser_t::get_string_param(const std::string& strategy, const std::string& param)
{
    json::result_t value;
    if (_find_param(strategy, param, value)) return json::as_string(value);

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return "";
}

std::vector<int64_t> strategy_parser_t::get_int_vec_param(const std::string& strategy, const std::string& param)
{
    std::vector<int64_t> result;
    json::result_t value;
    if (!_find_param(strategy, param, value)) return result;

    for (const auto& item : json::items(value)) result.push_back(json::as_int(item));
    return result;
}

std::vector<double> strategy_parser_t::get_double_vec_param(const std::string& strategy, const std::string& param)
{
    std::vector<double> result;
    json::result_t value;
    if (!_find_param(strategy, param, value)) return result;

    for (const auto& item : json::items(value)) result.push_back(json::as_double(item));
    return result;
}

std::vector<std::string> strategy_parser_t::get_str_vec_param(const std::string& strategy, const std::string& param)
{
    std::vector<std::string> result;
    json::result_t value;
    if (!_find_param(strategy, param, value)) return result;

    for (const auto& item : json::items(value)) result.push_back(json::as_string(item));
    return result;
}

std::map<std::string, double> strategy_parser_t::get_map_param(const std::string& strategy, const std::string& param)
{
    std::map<std::string, double> result;
    json::result_t value;
    if (!_find_param(strategy, param, value)) return result;

    for (const auto& name : json::member_names(value)) result[name] = json::as_double(value[name]);
    return result;
}
