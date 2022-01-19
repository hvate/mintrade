/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_CONF_CONF_T__
#define __PLOUTUS_CONF_CONF_T__

#include <jsoncpp/json/json.h>
#include <string>
#include <memory>
#include <map>
#include <mutex>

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
                static bool add(
                        const std::string & name,
                        const std::wstring & file)
                {
                    return reset(name, file);
                }
                static bool reset(
                        const std::string & name,
                        const std::wstring & file);
                static bool merge(
                        const std::string & name,
                        const std::wstring & file);
                static conf_t & get(const std::string & name);

                const Json::Value & operator [] (const std::string & key) const;
                void dump(const std::wstring & file);
                operator json_t()
                {
                    return root_;
                }

                ~conf_t();
            private:
                conf_t();
                conf_t(const std::wstring & file);
                conf_t(const conf_t &) = delete;
                conf_t & operator = (const conf_t &) = delete;
                void merge(conf_t & conf);
            private:
                static std::map<std::string, std::shared_ptr<conf_t>> _name2conf;
                static std::mutex _mutex;
                Json::Value root_;
        };
    }
}

#endif
