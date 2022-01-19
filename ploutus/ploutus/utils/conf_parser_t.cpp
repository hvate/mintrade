/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "conf_parser_t.h"
#include "../conf/conf_t.h"
#include <cassert>
#include <vector>
#include <mutex>

using namespace ploutus::utils;
using ploutus::conf::conf_t;
using std::string;
using std::map;
using std::pair;
using std::vector;

static const conf_t::json_t & _get_conf_json(
    const std::string & conf,
    const std::string & key)
{
    return conf_t::get(conf)[key];
}

bool conf_parser_t::has_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    return _get_conf_json(conf, key).isMember(param);
}

double conf_parser_t::get_double_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    if (has_param(conf, key, param))
    {
        return _get_conf_json(conf, key)[param].asDouble();
    }
    return 0.0;
}

int conf_parser_t::get_int_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    if (has_param(conf, key, param))
    {
        return _get_conf_json(conf, key)[param].asInt();
    }
    return 0;
}

uint64_t conf_parser_t::get_uint64_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    if (has_param(conf, key, param))
    {
        return _get_conf_json(conf, key)[param].asUInt64();
    }
    return 0L;
}

std::string conf_parser_t::get_string_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    if (has_param(conf, key, param))
    {
        return _get_conf_json(conf, key)[param].asString();
    }
    return "";
}


std::vector<std::string> conf_parser_t::get_vec_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    std::vector<std::string> result;
    if (has_param(conf, key, param))
    {
        auto & json = _get_conf_json(conf, key)[param];
        for (auto iter : json)
        {
            result.push_back(iter.asString());
        }
        return result;
    }
    return result;
}

std::map<std::string, double> conf_parser_t::get_map_param(
    const std::string & conf,
    const std::string & key,
    const std::string & param)
{
    std::map<std::string, double> result;

    if (has_param(conf, key, param))
    {
        auto & json = _get_conf_json(conf, key)[param];
        auto members = json.getMemberNames();
        for (auto iter = members.begin(); iter != members.end(); ++iter)
        {
            result[*iter] = json[*iter].asDouble();
        }
        return result;
    }
    return result;
}
