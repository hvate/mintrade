/*
 * 2026 Hvate
 * All rights reserved.
 *
 * conf_t 实现 — 读 JSON 配置并登记；reset / merge 生成新对象替换登记项，旧对象移入 _retired 保留到进程结束。
 */

#include "conf_t.h"
#include "ploutus/log/logger_t.h"

#include <boost/filesystem.hpp>
#include <fstream>

using namespace ploutus::conf;
namespace json = ploutus::json;
namespace fs = boost::filesystem;

std::mutex conf_t::mutex_;
std::map<std::string, std::shared_ptr<conf_t>> conf_t::_name2conf;
std::vector<std::shared_ptr<conf_t>> conf_t::_retired;

bool conf_t::install(const std::string& name, std::shared_ptr<conf_t> conf)
{
    auto it = _name2conf.find(name);
    if (it == _name2conf.end())
    {
        _name2conf.emplace(name, std::move(conf));
        return false;
    }

    // 旧对象可能仍被其他线程通过 get() 的引用读取，不能释放
    _retired.push_back(std::move(it->second));
    it->second = std::move(conf);
    return true;
}

bool conf_t::reset(const std::string& name, const std::wstring& file)
{
    std::shared_ptr<conf_t> conf(new conf_t(file));
    std::unique_lock<std::mutex> lock(mutex_);
    const bool overwritten = install(name, std::move(conf));
    if (overwritten)
    {
        PLOUTUS_LOGW("[conf] Configuration of {} is overwritten", name);
    }
    return overwritten;
}

bool conf_t::merge(const std::string& name, const std::wstring& file)
{
    std::shared_ptr<conf_t> overlay(new conf_t(file));
    if (!overlay->loaded_ok_) return false;

    std::unique_lock<std::mutex> lock(mutex_);
    auto it = _name2conf.find(name);
    if (it == _name2conf.end())
    {
        install(name, std::move(overlay));
        return true;
    }

    // 合并成新文档后整体替换，不修改正在被读取的对象
    std::shared_ptr<conf_t> merged(new conf_t());
    const std::string text = json::merged_json(it->second->doc_.root(), overlay->doc_.root());
    if (!merged->doc_.parse_string(text, name))
    {
        PLOUTUS_LOGW("[conf] Failed to merge configuration of {} with file={} error={}", name, fs::path(file).string(), merged->doc_.error());
        return false;
    }
    install(name, std::move(merged));
    return true;
}

const conf_t& conf_t::get(const std::string& name)
{
    std::unique_lock<std::mutex> lock(mutex_);
    auto it = _name2conf.find(name);
    if (it == _name2conf.end())
    {
        std::wstring file(name.begin(), name.end());
        file += L".conf";
        if (fs::exists(fs::path(file)))
        {
            std::shared_ptr<conf_t> conf(new conf_t(file));
            if (_name2conf.insert(make_pair(name, conf)).second) return *conf;
        }
        static conf_t _dumb;
        return _dumb;
    }

    return *(it->second);
}

json::result_t conf_t::operator [] (const std::string& key) const
{
    return doc_.root()[key];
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
    const std::string path = fs::path(file).string();
    if (!doc_.parse_file(path))
    {
        PLOUTUS_LOGW("[conf] Failed to load configuration file={} error={}", path, doc_.error());
        return;
    }
    loaded_ok_ = true;
}

void conf_t::dump(const std::wstring& file) const
{
    std::ofstream ofs(fs::path(file).string(), std::ofstream::out | std::ofstream::trunc);
    ofs << json::to_json(doc_.root(), true);
}
