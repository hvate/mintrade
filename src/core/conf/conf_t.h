/*
 * 2026 Hvate
 * All rights reserved.
 *
 * conf_t — 全局 JSON 配置登记表：按名字 install / reset / merge / get。
 *
 * 线程模型：已登记的 conf_t 对象内容不再修改。reset/merge 生成新对象替换登记项，
 * 被替换的旧对象移入 _retired 保留到进程结束，所以 get() 返回的引用以及
 * 由它取出的 json_t（指向文档内部的视图）始终有效、内容不变（只是可能是旧版本）。
 * reset/merge 一般只在启动或手工重载时调用，保留旧对象的内存开销可以忽略。
 */
#ifndef __PLOUTUS_CONF_CONF_T__
#define __PLOUTUS_CONF_CONF_T__

#include "ploutus/json/json.h"

#include <map>
#include <mutex>
#include <string>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace conf
    {
        class conf_t
        {
            public:
                typedef json::element_t json_t;

            public:
                /*
                 * @deprecated
                 */
                static bool add(const std::string& name, const std::wstring& file)
                {
                    return reset(name, file);
                }

                void dump(const std::wstring& file) const;
                static const conf_t& get(const std::string& name);
                /* 根对象的成员；键不存在时结果带 NO_SUCH_FIELD，用 json::as_xxx 取值会得到默认值。 */
                json::result_t operator[](const std::string& key) const;
                static bool reset(const std::string& name, const std::wstring& file);
                static bool merge(const std::string& name, const std::wstring& file);

                operator json_t() const
                {
                    return doc_.root();
                }

                ~conf_t();

            private:
                conf_t();
                explicit conf_t(const std::wstring& file);
                conf_t(const conf_t&) = delete;
                conf_t& operator = (const conf_t&) = delete;
                /* 持锁调用：登记新对象，旧对象移入 _retired；返回是否覆盖了已有项。 */
                static bool install(const std::string& name, std::shared_ptr<conf_t> conf);

            private:
                bool loaded_ok_;
                json::document_t doc_;   // 打不开或解析失败时是空对象 {}
                static std::mutex mutex_;
                static std::map<std::string, std::shared_ptr<conf_t>> _name2conf;
                static std::vector<std::shared_ptr<conf_t>> _retired;   // 被替换的旧对象，保证外部引用不悬空
        };
    }
}

#endif
