/*
 * 2026 Hvate
 * All rights reserved.
 *
 * conf_t — 全局 JSON 配置 registry（add/reset/merge/get by name）。
 */
#ifndef __PLOUTUS_CONF_CONF_T__
#define __PLOUTUS_CONF_CONF_T__

#include <json/json.h>

#include <map>
#include <mutex>
#include <string>
#include <memory>

namespace ploutus
{
    namespace conf
    {
        class conf_t
        {
            public:
                typedef Json::Value json_t;

            public:
                /**
                 * @deprecated
                */
                static bool add(const std::string& name, const std::wstring& file)
                {
                    return reset(name, file);
                }

                void dump(const std::wstring& file);
                static conf_t& get(const std::string& name);
                const Json::Value& operator[](const std::string& key) const;
                static bool reset(const std::string& name, const std::wstring& file);
                static bool merge(const std::string& name, const std::wstring& file);

                operator json_t()
                {
                    return root_;
                }

                ~conf_t();

            private:
                conf_t();
                explicit conf_t(const std::wstring& file);
                conf_t(const conf_t&) = delete;
                conf_t& operator = (const conf_t&) = delete;
                void merge(conf_t& conf);

            private:
                bool loaded_ok_;
                Json::Value root_;
                static std::mutex mutex_;
                static std::map<std::string, std::shared_ptr<conf_t>> _name2conf;
        };
    }
}

#endif
