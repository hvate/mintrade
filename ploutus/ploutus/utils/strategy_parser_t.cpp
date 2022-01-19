/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "strategy_parser_t.h"
#include "../conf/conf_t.h"
#include <cassert>
#include <cmath>
#include <vector>
#include <mutex>
#include "../log/logger_t.h"

using namespace ploutus::utils;
using ploutus::conf::conf_t;
using std::string;
using std::map;
using std::pair;
using std::vector;
using ploutus::log::logger_t;

static const conf_t::json_t & _get_strategy_json(const std::string & strategy)
{
    return conf_t::get("strategy")[strategy];
}


std::vector<std::string> strategy_parser_t::get_all_strategy()
{
    std::vector<string> result;
    auto root = conf_t::json_t(conf_t::get("strategy"));

    auto members = root.getMemberNames();
    for (auto it : members)
    {
        result.push_back(it);
    }
    return result;
}


bool strategy_parser_t::has_param(
    const std::string & strategy,
    const std::string & param)
{
    return _get_strategy_json(strategy).isMember(param);
}

double strategy_parser_t::get_double_param(
    const std::string & strategy,
    const std::string & param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asDouble();
    }

    std::cout << "strategy_parser_t cannot find " << param << "\n";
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

    logger_t::erro("[strategy_parser] CANNOT find {} in {}",
                   param, strategy);
    return NAN;
}

int strategy_parser_t::get_int_param(
    const std::string & strategy,
    const std::string & param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asInt();
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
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

uint64_t strategy_parser_t::get_uint64_param(
    const std::string & strategy,
    const std::string & param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asUInt64();
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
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

std::string strategy_parser_t::get_string_param(
    const std::string & strategy,
    const std::string & param)
{
    if (_get_strategy_json(strategy).isMember(param))
    {
        return _get_strategy_json(strategy)[param].asString();
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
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

std::vector<int64_t> strategy_parser_t::get_int_vec_param(
    const std::string & strategy,
    const std::string & param)
{
    std::vector<int64_t> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto & json = _get_strategy_json(strategy)[param];
        for (auto iter : json)
        {
            result.push_back(iter.asInt());
        }
        return result;
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");
    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto & json = _get_strategy_json(it)[param];
            for (auto iter : json)
            {
                result.push_back(iter.asInt());
            }
            return result;
        }
    }
    return result;
}

std::vector<double> strategy_parser_t::get_double_vec_param(
    const std::string & strategy,
    const std::string & param)
{
    std::vector<double> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto & json = _get_strategy_json(strategy)[param];
        for (auto iter : json)
        {
            result.push_back(iter.asDouble());
        }
        return result;
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");
    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto & json = _get_strategy_json(it)[param];
            for (auto iter : json)
            {
                result.push_back(iter.asDouble());
            }
            return result;
        }
    }
    return result;
}


std::vector<std::string> strategy_parser_t::get_str_vec_param(
    const std::string & strategy,
    const std::string & param)
{
    std::vector<std::string> result;
    if (_get_strategy_json(strategy).isMember(param))
    {
        auto & json = _get_strategy_json(strategy)[param];
        for (auto iter : json)
        {
            result.push_back(iter.asString());
        }
        return result;
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");
    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto & json = _get_strategy_json(it)[param];
            for (auto iter : json)
            {
                result.push_back(iter.asString());
            }
            return result;
        }
    }
    return result;
}

std::map<std::string, double> strategy_parser_t::get_map_param(
    const std::string & strategy,
    const std::string & param)
{
    std::map<std::string, double> result;

    if (_get_strategy_json(strategy).isMember(param))
    {
        auto & json = _get_strategy_json(strategy)[param];
        auto members = json.getMemberNames();
        for (auto iter = members.begin(); iter != members.end(); ++iter)
        {
            result[*iter] = json[*iter].asDouble();
        }
        return result;
    }
    std::cout << "strategy_parser_t cannot find " << param << "\n";
    assert(_get_strategy_json(strategy).isMember("group"));
    std::vector<std::string> groups = get_str_vec_param(strategy, "group");
    for (auto it : groups)
    {
        if (_get_strategy_json(it).isMember(param))
        {
            auto & json = _get_strategy_json(it)[param];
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


