/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "conf/conf_t.h"
#include "strategy_parser_t.h"
#include "ploutus/log/logger_t.h"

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

double strategy_parser_t::get_double_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asDouble();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    if (!_get_strategy_json(strategy).isMember("group"))
    {
        return NAN;
    }

    std::vector<std::string> groups = get_str_vec_param(strategy, "group");
    for (auto it : groups)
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
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asInt();
        }
    }

    assert(_get_strategy_json(strategy).isMember(param));
    return 0;
}

uint64_t strategy_parser_t::get_uint64_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asUInt64();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asUInt64();
        }
    }

    assert(_get_strategy_json(strategy).isMember(param));
    return 0L;
}

std::string strategy_parser_t::get_string_param(const std::string& strategy, const std::string& param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asString();
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            return _get_strategy_json(it)[param].asString();
        }
    }

    assert(_get_strategy_json(strategy).isMember(param));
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
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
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
        auto & json = _get_strategy_json(strategy)[param];
        result.reserve(result.size() + json.size());
        std::transform(json.begin(), json.end(), std::back_inserter(result),
            [](const auto& val) { return val.asDouble(); });

        return result;
    }

    PLOUTUS_LOGW("[strategy_parser] cannot find {} in {}", param, strategy);
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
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
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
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
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");

    for (auto it : groups)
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

