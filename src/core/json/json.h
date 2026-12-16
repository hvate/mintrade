/*
 * 2026 Hvate
 * All rights reserved.
 *
 * json — simdjson DOM 的薄封装：读文件/字符串、宽松取值、按键名遍历、写 JSON。
 *
 * 取值规则沿用原 jsoncpp 的 asXxx()：
 * - 键不存在、下标越界或值为 null：返回调用方给的默认值；
 * - 数值之间、bool 与数值之间按 jsoncpp 规则转换（实数转整数截断，超出范围抛异常）；
 * - 数值/bool 转字符串；字符串、数组、对象转数值抛 std::runtime_error；
 * - 对非对象取键（simdjson 的 INCORRECT_TYPE）抛 std::runtime_error。
 *
 * element_t 只是指向 document_t 内部缓冲的视图，document_t 销毁后不能再用。
 * 文档解析完不再修改，多线程同时读是安全的。
 */
#ifndef __PLOUTUS_JSON_JSON__
#define __PLOUTUS_JSON_JSON__

#include <simdjson.h>

#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace ploutus
{
    namespace json
    {
        typedef simdjson::dom::element element_t;
        typedef simdjson::simdjson_result<simdjson::dom::element> result_t;

        /*
         * 一份解析好的 JSON 文档，默认是空对象 {}。
         *
         * 读入时兼容原 jsoncpp 的宽松写法：去掉 UTF-8 BOM、行注释、块注释和对象/数组末尾多余的逗号；
         * 同一对象里键重复时保留最后一个（打 WARN）。根值之后有多余内容视为格式错误。
         */
        class document_t
        {
            public:
                document_t();
                document_t(document_t&&) noexcept;
                document_t& operator = (document_t&&) noexcept;
                ~document_t();

                /* 读文件；失败时返回 false，文档保持原样，error() 给出原因。 */
                bool parse_file(const std::string& path);
                /* 解析字符串；失败时返回 false，文档保持原样。 */
                bool parse_string(const std::string& text, const std::string& source = "<string>");

                element_t root() const { return root_; }
                const std::string& error() const { return error_; }

            private:
                document_t(const document_t&) = delete;
                document_t& operator = (const document_t&) = delete;
                bool load(std::string text, const std::string& source);

            private:
                std::unique_ptr<simdjson::dom::parser> parser_;
                element_t root_;
                std::string error_;
        };

        /* 键不存在、下标越界或值为 null。 */
        bool is_null(const result_t& v);
        bool is_object(const result_t& v);
        bool is_array(const result_t& v);
        bool is_string(const result_t& v);
        /* v 是对象且含有 key；v 不存在或不是对象时为 false。 */
        bool has(const result_t& v, const std::string& key);

        int as_int(const result_t& v, int def = 0);
        int64_t as_int64(const result_t& v, int64_t def = 0);
        uint64_t as_uint64(const result_t& v, uint64_t def = 0);
        double as_double(const result_t& v, double def = 0.0);
        bool as_bool(const result_t& v, bool def = false);
        std::string as_string(const result_t& v, const std::string& def = std::string());

        /* 对象的键，按字典序排好、无重复；v 不存在或为 null 时为空，不是对象时抛异常。 */
        std::vector<std::string> member_names(const result_t& v);
        /* 数组按顺序返回元素；对象按键名字典序返回值；其余为空。 */
        std::vector<element_t> items(const result_t& v);
        /* 数组/对象的元素个数，其余为 0。 */
        size_t size(const result_t& v);

        /* 写成 JSON 文本；对象按键名字典序输出。styled 为 true 时缩进 3 格、每个成员一行。 */
        std::string to_json(const result_t& v, bool styled = false);
        /*
         * 深度合并，返回合并后的 JSON 文本（规则同原 conf_t）：
         * 两边都是对象才合并；同名键两边都是对象时递归合并，否则 overlay 覆盖。
         */
        std::string merged_json(const result_t& base, const result_t& overlay);

        // 以上函数的 element_t 版本：element_t 左值不能直接转成 result_t
        inline bool is_null(const element_t& v) { return is_null(result_t(element_t(v))); }
        inline bool is_object(const element_t& v) { return is_object(result_t(element_t(v))); }
        inline bool is_array(const element_t& v) { return is_array(result_t(element_t(v))); }
        inline bool is_string(const element_t& v) { return is_string(result_t(element_t(v))); }
        inline bool has(const element_t& v, const std::string& key) { return has(result_t(element_t(v)), key); }
        inline int as_int(const element_t& v, int def = 0) { return as_int(result_t(element_t(v)), def); }
        inline int64_t as_int64(const element_t& v, int64_t def = 0) { return as_int64(result_t(element_t(v)), def); }
        inline uint64_t as_uint64(const element_t& v, uint64_t def = 0) { return as_uint64(result_t(element_t(v)), def); }
        inline double as_double(const element_t& v, double def = 0.0) { return as_double(result_t(element_t(v)), def); }
        inline bool as_bool(const element_t& v, bool def = false) { return as_bool(result_t(element_t(v)), def); }
        inline std::string as_string(const element_t& v, const std::string& def = std::string()) { return as_string(result_t(element_t(v)), def); }
        inline std::vector<std::string> member_names(const element_t& v) { return member_names(result_t(element_t(v))); }
        inline std::vector<element_t> items(const element_t& v) { return items(result_t(element_t(v))); }
        inline size_t size(const element_t& v) { return size(result_t(element_t(v))); }
        inline std::string to_json(const element_t& v, bool styled = false) { return to_json(result_t(element_t(v)), styled); }
        inline std::string merged_json(const element_t& base, const element_t& overlay) { return merged_json(result_t(element_t(base)), result_t(element_t(overlay))); }

        /*
         * 顺序拼 JSON 文本，键按写入顺序输出。
         *
         *   writer_t w;
         *   w.begin_object().field("orders", 3).key("list").begin_array().value("a").end_array().end_object();
         *   w.str();   // {"orders":3,"list":["a"]}
         */
        class writer_t
        {
            public:
                writer_t& begin_object();
                writer_t& end_object();
                writer_t& begin_array();
                writer_t& end_array();
                writer_t& key(const std::string& name);

                writer_t& null();
                writer_t& value(bool v);
                writer_t& value(double v);
                writer_t& value(const char* v);
                writer_t& value(const std::string& v);

                template <typename T, typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value, int>::type = 0>
                writer_t& value(T v)
                {
                    if (std::is_signed<T>::value) return int_value(static_cast<int64_t>(v));
                    return uint_value(static_cast<uint64_t>(v));
                }

                template <typename T>
                writer_t& field(const std::string& name, const T& v)
                {
                    return key(name).value(v);
                }

                const std::string& str() const { return out_; }

            private:
                writer_t& int_value(int64_t v);
                writer_t& uint_value(uint64_t v);
                void before_value();

            private:
                std::string out_;
                std::vector<bool> first_;   // 每层容器是否还没写过元素
                bool after_key_ = false;
        };
    }
}

#endif
