/*
* Copyrights (c) 2016 Zhenyu Wu
* All rights reserved.
*/

#include "conf_t.h"
#include "../log/logger_t.h"
#include <boost/filesystem.hpp>
#include <fstream>
#include <sstream>

using namespace ploutus::conf;
using ploutus::log::logger_t;
using boost::filesystem::exists;
using boost::filesystem::path;
using std::string;
using std::wstring;
using std::shared_ptr;
using std::map;
using std::mutex;
using std::unique_lock;
using std::getline;
using std::endl;

map<string, shared_ptr<conf_t>> conf_t::_name2conf;
mutex conf_t::_mutex;

bool conf_t::reset(const string & name, const wstring & file)
{
    unique_lock<mutex> lock(_mutex);
    shared_ptr<conf_t> conf(new conf_t(file));
    bool overwritten = false;
    if (_name2conf.find(name) != _name2conf.end())
    {
        logger_t::warn("Configuration of {} is overwritten", name);
        overwritten = true;
    }
    _name2conf[name] = conf;
    return overwritten;
}

bool conf_t::merge(const string & name, const wstring & file)
{
    unique_lock<mutex> lock(_mutex);
    shared_ptr<conf_t> conf(new conf_t(file));
    if (_name2conf.find(name) != _name2conf.end())
    {
        _name2conf[name] = conf;
        return false;
    }
    _name2conf[name]->merge(*conf);
    return true;
}

conf_t & conf_t::get(const string & name)
{
    unique_lock<mutex> lock(_mutex);
    auto it = _name2conf.find(name);
    if (it == _name2conf.end())
    {
        wstring file(name.begin(), name.end());
        file += L".conf";
        if (exists(file))
        {
            shared_ptr<conf_t> conf(new conf_t(file));
            if (_name2conf.insert(make_pair(name, conf)).second)
            {
                return *conf;
            }
        }
        static conf_t _dumb;
        return _dumb;
    }
    return *(it->second);
}

static inline void _merge(Json::Value &a, Json::Value &b)
{
    if (!a.isObject() || !b.isObject())
    {
        return;
    }

    for (const auto& key : b.getMemberNames())
    {
        if (a[key].type() == Json::objectValue
                && b[key].type() == Json::objectValue)
        {
            _merge(a[key], b[key]);
        }
        else
        {
            a[key] = b[key];
        }
    }
}

void conf_t::merge(conf_t & conf)
{
    _merge(root_, conf.root_);
}

const Json::Value & conf_t::operator [] (const std::string & key) const
{
    return root_[key];
}

conf_t::~conf_t()
{
}

conf_t::conf_t()
{
}

conf_t::conf_t(const wstring & file)
{
    Json::Reader reader;
    std::ifstream ifs(path(file).string(), std::ifstream::in);
    reader.parse(ifs, root_);
}

void conf_t::dump(const wstring & file)
{
    Json::StyledWriter writer;
    std::ofstream ofs(path(file).string(), std::ofstream::out | std::ofstream::trunc);
    writer.write(root_);
}

