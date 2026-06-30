/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "conf_t.h"
#include "ploutus/log/logger_t.h"

#include <boost/filesystem.hpp>
#include <fstream>

using namespace ploutus::conf;
namespace fs = boost::filesystem;

std::mutex conf_t::_mutex;
std::map<std::string, std::shared_ptr<conf_t>> conf_t::_name2conf;

bool conf_t::reset(const std::string& name, const std::wstring& file)
{
    std::unique_lock<std::mutex> lock(_mutex);
    bool overwritten = false;
    std::shared_ptr<conf_t> conf(new conf_t(file));

    if (_name2conf.find(name) != _name2conf.end())
    {
        PLOUTUS_LOGW("Configuration of {} is overwritten", name);
        overwritten = true;
    }
    _name2conf[name] = conf;
    return overwritten;
}

bool conf_t::merge(const std::string& name, const std::wstring& file)
{
    std::unique_lock<std::mutex> lock(_mutex);
    std::shared_ptr<conf_t> conf(new conf_t(file));
    if (!conf->loaded_ok_)
    {
        return false;
    }

    auto it = _name2conf.find(name);
    if (it == _name2conf.end())
    {
        _name2conf[name] = conf;
        return true;
    }

    it->second->merge(*conf);
    return true;
}

conf_t& conf_t::get(const std::string& name)
{
    std::unique_lock<std::mutex> lock(_mutex);
    auto it = _name2conf.find(name);
    if (it == _name2conf.end())
    {
        std::wstring file(name.begin(), name.end());
        file += L".conf";
        if (fs::exists(fs::path(file)))
        {
            std::shared_ptr<conf_t> conf(new conf_t(file));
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

static inline void _merge(Json::Value& a, Json::Value& b)
{
    if (!a.isObject() || !b.isObject())
    {
        return;
    }

    for (const auto& key : b.getMemberNames())
    {
        if (a[key].type() == Json::objectValue && b[key].type() == Json::objectValue)
        {
            _merge(a[key], b[key]);
        }
        else
        {
            a[key] = b[key];
        }
    }
}

void conf_t::merge(conf_t& conf)
{
    _merge(root_, conf.root_);
}

const Json::Value& conf_t::operator [] (const std::string& key) const
{
    return root_[key];
}

conf_t::~conf_t()
{
}

conf_t::conf_t()
    : loaded_ok_(true)
{
}

conf_t::conf_t(const std::wstring& file)
    : loaded_ok_(false)
{
    Json::Reader reader;
    const std::string path = fs::path(file).string();
    std::ifstream ifs(path, std::ifstream::in);
    if (!ifs.is_open())
    {
        PLOUTUS_LOGW("Failed to open configuration file: {}", path);
        return;
    }

    if (!reader.parse(ifs, root_))
    {
        PLOUTUS_LOGW("Failed to parse configuration file: {}", path);
        root_ = Json::Value(Json::objectValue);
        return;
    }
    loaded_ok_ = true;
}

void conf_t::dump(const std::wstring& file)
{
    Json::StyledWriter writer;
    std::ofstream ofs(fs::path(file).string(), std::ofstream::out | std::ofstream::trunc);
    ofs << writer.write(root_);
}
