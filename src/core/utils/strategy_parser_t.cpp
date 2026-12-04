/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "conf/conf_t.h"
#include "strategy_parser_t.h"
#include "ploutus/log/logger_t.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <vector>

using ploutus::conf::conf_t;
using namespace ploutus::utils;

static const conf_t::json_t& _get_strategy_json(const std::string& strategy)
{
    return conf_t::get("strategy")[strategy];
}

std::vector<std::string> strategy_parser_t::get_all_strategy()
{
    auto root = conf_t::json_t(conf_t::get("strategy"));
    return root.getMemberNames();
}

bool strategy_parser_t::has_param(const std::string& strategy, const std::string& param)
{
    return _get_strategy_json(strategy).isMember(param);
}

std::vector<std::string> strategy_parser_t::_get_groups(const std::string& strategy)
{
    std::vector<std::string> result;
    const auto& json = _get_strategy_json(strategy);
    if (!json.isMember("group"))
    {
        return result;
    }

    const auto& groups = json["group"];
    result.reserve(groups.size());
    std::transform(groups.begin(), groups.end(), std::back_inserter(result),
        [](const auto& val) { return val.asString(); });
    return result;
}

bool strategy_parser_t::_has_inherited(const std::string& strategy, const std::string& param)
{
    const auto& groups = _get_groups(strategy);
    for (const auto& group : groups)
    {
        if (_get_strategy_json(group).isMember(param))
        {
            return true;
        }
    }
    return false;
}

void strategy_parser_t::require_param(const std::string& strategy, const std::string& param)
{
    if (has_param(strategy, param) || _has_inherited(strategy, param))
    {
        return;
    }

    PLOUTUS_LOGE("[strategy_parser] required param '{}' missing in strategy '{}' (and its groups)", param, strategy);
    throw std::runtime_error("strategy_parser: required param '" + param + "' missing in strategy '" + strategy + "'");
}

double strategy_parser_t::get_double_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asDouble();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asDouble();
        }
    }

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return NAN;
}

int strategy_parser_t::get_int_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asInt();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asInt();
        }
    }

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return 0;
}

uint64_t strategy_parser_t::get_uint64_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asUInt64();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asUInt64();
        }
    }

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return 0L;
}

std::string strategy_parser_t::get_string_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asString();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asString();
        }
    }

    PLOUTUS_LOGE("[strategy_parser] CANNOT find {} in {}", param, strategy);
    return "";
}

std::vector<int64_t> strategy_parser_t::get_int_vec_param(const std::string& strategy, const std::string& param)
{
    std::vector<int64_t> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto& json = _get_strategy_json(strategy)[param];
        result.reserve(result.size() + json.size());
        std::transform(json.begin(), json.end(), std::back_inserter(result), 
            [](const auto& val) { return val.asInt(); });

        return result;
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto& json = _get_strategy_json(it)[param];
            result.reserve(result.size() + json.size());
            std::transform(json.begin(), json.end(), std::back_inserter(result),
                [](const auto& val) { return val.asInt(); });

            return result;
        }
    }
    return result;
}

std::vector<double> strategy_parser_t::get_double_vec_param(const std::string& strategy, const std::string& param)
{
    std::vector<double> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto& json = _get_strategy_json(strategy)[param];
        result.reserve(result.size() + json.size());
        std::transform(json.begin(), json.end(), std::back_inserter(result),
            [](const auto& val) { return val.asDouble(); });

        return result;
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto& json = _get_strategy_json(it)[param];
            result.reserve(result.size() + json.size());
            std::transform(json.begin(), json.end(), std::back_inserter(result),
                [](const auto& val) { return val.asDouble(); });

            return result;
        }
    }
    return result;
}

std::vector<std::string> strategy_parser_t::get_str_vec_param(const std::string& strategy, const std::string& param)
{
    std::vector<std::string> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto& json = _get_strategy_json(strategy)[param];
        result.reserve(result.size() + json.size());
        std::transform(json.begin(), json.end(), std::back_inserter(result),
            [](const auto& val) { return val.asString(); });

        return result;
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto& json = _get_strategy_json(it)[param];
            result.reserve(result.size() + json.size());
            std::transform(json.begin(), json.end(), std::back_inserter(result),
                [](const auto& val) { return val.asString(); });

            return result;
        }
    }
    return result;
}

std::map<std::string, double> strategy_parser_t::get_map_param(const std::string& strategy, const std::string& param)
{
    std::map<std::string, double> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto& json = _get_strategy_json(strategy)[param];
        auto members = json.getMemberNames();
        for (auto iter = members.begin(); iter != members.end(); ++iter)
        {
            result[*iter] = json[*iter].asDouble();
        }
        return result;
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    const auto groups = _get_groups(strategy);
    for (const auto& it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto& json = _get_strategy_json(it)[param];
            auto members = json.getMemberNames();
            for (auto iter = members.begin(); iter != members.end(); ++iter)
            {
                result[*iter] = json[*iter].asDouble();
            }
            return result;
        }
    }
    return result;
}

