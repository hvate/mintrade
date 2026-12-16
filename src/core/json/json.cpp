/*
 * 2026 Hvate
 * All rights reserved.
 *
 * json.cpp — simdjson DOM 封装的实现。
 */

#include "json.h"

#include "ploutus/log/logger_t.h"

#include <cinttypes>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace ploutus
{
    namespace json
    {
    namespace
    {
        const char* const k_log_tag = "[json]";
        const size_t k_max_dup_logs = 10;   // 重复键最多逐条打这么多条 WARN
        const size_t k_styled_line = 74;    // 带缩进输出时，短的标量数组写在一行（同 jsoncpp StyledWriter）

        [[noreturn]] void throw_type(const char* target)
        {
            throw std::runtime_error(std::string("json: value is not convertible to ") + target);
        }

        // 取值前的统一判断：缺失或 null 返回 false；对非对象取键等错误抛异常
        bool present(const result_t& v, element_t& out)
        {
            const simdjson::error_code err = v.error();
            if (err == simdjson::NO_SUCH_FIELD || err == simdjson::INDEX_OUT_OF_BOUNDS) return false;

            if (err) throw std::runtime_error(std::string("json: ") + simdjson::error_message(err));
            out = v.value_unsafe();
            return !out.is_null();
        }

        // 对象的成员，键相同时后出现的覆盖前面的（同 jsoncpp），按键名排序
        std::map<std::string_view, element_t> members(const simdjson::dom::object& obj)
        {
            std::map<std::string_view, element_t> result;
            for (const simdjson::dom::key_value_pair& kv : obj) result[kv.key] = kv.value;
            return result;
        }

        // 字符串外的宽松写法改成标准 JSON：注释换成空格（保留换行），对象/数组末尾多出的逗号去掉。
        // 块注释没闭合时不动，交给解析报错
        void relax_syntax(std::string& s)
        {
            bool in_string = false;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const char c = s[i];
                if (in_string)
                {
                    if (c == '\\')
                    {
                        ++i;
                    }
                    else if (c == '"')
                    {
                        in_string = false;
                    }
                    continue;
                }

                if (c == '"')
                {
                    in_string = true;
                    continue;
                }

                if (c == '}' || c == ']')
                {
                    size_t j = i;
                    while (j > 0 && (s[j - 1] == ' ' || s[j - 1] == '\t' || s[j - 1] == '\n' || s[j - 1] == '\r')) --j;
                    if (j > 0 && s[j - 1] == ',') s[j - 1] = ' ';
                    continue;
                }

                if (c != '/' || i + 1 >= s.size()) continue;

                if (s[i + 1] == '/')
                {
                    size_t j = i;
                    while (j < s.size() && s[j] != '\n') s[j++] = ' ';
                    i = j;
                }
                else if (s[i + 1] == '*')
                {
                    const size_t end = s.find("*/", i + 2);
                    if (end == std::string::npos) return;
                    for (size_t j = i; j < end + 2; ++j)
                    {
                        if (s[j] != '\n') s[j] = ' ';
                    }
                    i = end + 1;
                }
            }
        }

        void collect_duplicates(const element_t& v, const std::string& path, std::vector<std::string>& out)
        {
            simdjson::dom::object obj;
            simdjson::dom::array arr;
            if (!v.get_object().get(obj))
            {
                std::set<std::string_view> seen;
                for (const simdjson::dom::key_value_pair& kv : obj)
                {
                    const std::string child = path.empty() ? std::string(kv.key) : path + "." + std::string(kv.key);
                    if (!seen.insert(kv.key).second) out.push_back(child);
                    collect_duplicates(kv.value, child, out);
                }
            }
            else if (!v.get_array().get(arr))
            {
                size_t index = 0;
                for (const element_t& item : arr)
                {
                    collect_duplicates(item, path + "[" + std::to_string(index) + "]", out);
                    ++index;
                }
            }
        }

        // 与 jsoncpp 一致：小数点按 '.'，没有小数点和指数时补 ".0"，便于区分整数
        std::string format_double(double d)
        {
            char buf[40];
            std::snprintf(buf, sizeof(buf), "%.15g", d);
            if (std::strtod(buf, nullptr) != d) std::snprintf(buf, sizeof(buf), "%.17g", d);
            std::string s(buf);
            for (char& c : s)
            {
                if (c == ',') c = '.';
            }

            if (s.find_first_of(".eEni") == std::string::npos) s += ".0";
            return s;
        }

        void append_double(std::string& out, double d)
        {
            // NaN 写 null、无穷写 ±1e+9999，同 jsoncpp
            if (d != d)
            {
                out += "null";
            }
            else if (d > 1.7976931348623157e308)
            {
                out += "1e+9999";
            }
            else if (d < -1.7976931348623157e308)
            {
                out += "-1e+9999";
            }
            else
            {
                out += format_double(d);
            }
        }

        void append_quoted(std::string& out, std::string_view s)
        {
            static const char k_hex[] = "0123456789abcdef";
            out += '"';
            for (const char ch : s)
            {
                const unsigned char c = static_cast<unsigned char>(ch);
                switch (c)
                {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\b': out += "\\b"; break;
                    case '\f': out += "\\f"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (c < 0x20)
                        {
                            out += "\\u00";
                            out += k_hex[c >> 4];
                            out += k_hex[c & 0x0f];
                        }
                        else
                        {
                            out += ch;
                        }
                        break;
                }
            }
            out += '"';
        }

        void append_scalar(std::string& out, const element_t& v)
        {
            switch (v.type())
            {
                case simdjson::dom::element_type::INT64: out += std::to_string(v.get_int64().value_unsafe()); break;
                case simdjson::dom::element_type::UINT64: out += std::to_string(v.get_uint64().value_unsafe()); break;
                case simdjson::dom::element_type::DOUBLE: append_double(out, v.get_double().value_unsafe()); break;
                case simdjson::dom::element_type::STRING: append_quoted(out, v.get_string().value_unsafe()); break;
                case simdjson::dom::element_type::BOOL: out += v.get_bool().value_unsafe() ? "true" : "false"; break;
                default: out += "null"; break;
            }
        }

        void newline(std::string& out, int depth)
        {
            out += '\n';
            out.append(static_cast<size_t>(depth) * 3, ' ');
        }

        void write_element(std::string& out, const element_t& v, bool styled, int depth);

        void write_array(std::string& out, const simdjson::dom::array& arr, bool styled, int depth)
        {
            if (arr.size() == 0)
            {
                out += "[]";
                return;
            }

            if (!styled)
            {
                out += '[';
                bool first = true;
                for (const element_t& item : arr)
                {
                    if (!first) out += ',';
                    first = false;
                    write_element(out, item, false, depth);
                }
                out += ']';
                return;
            }

            // 没有非空的数组/对象且不长时写在一行：[ 1, 2, {} ]（同 jsoncpp StyledWriter）
            bool one_line = true;
            std::string line = "[ ";
            bool first = true;
            for (const element_t& item : arr)
            {
                if (size(item) > 0)
                {
                    one_line = false;
                    break;
                }

                if (!first) line += ", ";
                first = false;
                write_element(line, item, false, depth);
            }
            line += " ]";
            if (one_line && line.size() <= k_styled_line)
            {
                out += line;
                return;
            }

            out += '[';
            first = true;
            for (const element_t& item : arr)
            {
                if (!first) out += ',';
                first = false;
                newline(out, depth + 1);
                write_element(out, item, true, depth + 1);
            }
            newline(out, depth);
            out += ']';
        }

        void write_object(std::string& out, const simdjson::dom::object& obj, bool styled, int depth)
        {
            const std::map<std::string_view, element_t> sorted = members(obj);
            if (sorted.empty())
            {
                out += "{}";
                return;
            }
            out += '{';
            bool first = true;
            for (const auto& kv : sorted)
            {
                if (!first) out += ',';
                first = false;
                if (styled) newline(out, depth + 1);
                append_quoted(out, kv.first);
                out += styled ? " : " : ":";
                write_element(out, kv.second, styled, depth + 1);
            }

            if (styled) newline(out, depth);
            out += '}';
        }

        void write_element(std::string& out, const element_t& v, bool styled, int depth)
        {
            simdjson::dom::object obj;
            simdjson::dom::array arr;
            if (!v.get_object().get(obj))
            {
                write_object(out, obj, styled, depth);
            }
            else if (!v.get_array().get(arr))
            {
                write_array(out, arr, styled, depth);
            }
            else
            {
                append_scalar(out, v);
            }
        }

        // 两边都是对象时调用
        void write_merged(std::string& out, const simdjson::dom::object& base, const simdjson::dom::object& overlay)
        {
            std::map<std::string_view, std::pair<const element_t*, const element_t*>> keys;
            const std::map<std::string_view, element_t> left = members(base);
            const std::map<std::string_view, element_t> right = members(overlay);
            for (const auto& kv : left) keys[kv.first].first = &kv.second;
            for (const auto& kv : right) keys[kv.first].second = &kv.second;

            out += '{';
            bool first = true;
            for (const auto& kv : keys)
            {
                if (!first) out += ',';
                first = false;
                append_quoted(out, kv.first);
                out += ':';

                const element_t* a = kv.second.first;
                const element_t* b = kv.second.second;
                simdjson::dom::object oa;
                simdjson::dom::object ob;
                if (a && b && !a->get_object().get(oa) && !b->get_object().get(ob))
                {
                    write_merged(out, oa, ob);
                }
                else
                {
                    write_element(out, b ? *b : *a, false, 0);
                }
            }
            out += '}';
        }
    } // namespace

        document_t::document_t()
          : parser_(new simdjson::dom::parser())
        {
            static const char k_empty[] = "{}";
            if (parser_->parse(k_empty, sizeof(k_empty) - 1).get(root_)) throw std::runtime_error("json: cannot create empty document");
        }

        document_t::document_t(document_t&&) noexcept = default;
        document_t& document_t::operator = (document_t&&) noexcept = default;
        document_t::~document_t() = default;

        bool document_t::parse_file(const std::string& path)
        {
            std::ifstream input(path, std::ios::in | std::ios::binary);
            if (!input.is_open())
            {
                error_ = "cannot open file";
                return false;
            }
            std::ostringstream buffer;
            buffer << input.rdbuf();
            if (input.bad())
            {
                error_ = "read failed";
                return false;
            }
            return load(buffer.str(), path);
        }

        bool document_t::parse_string(const std::string& text, const std::string& source)
        {
            return load(text, source);
        }

        bool document_t::load(std::string text, const std::string& source)
        {
            if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
            relax_syntax(text);

            std::unique_ptr<simdjson::dom::parser> parser(new simdjson::dom::parser());
            element_t root;
            simdjson::error_code err = parser->parse(text).get(root);
            if (err)
            {
                error_ = simdjson::error_message(err);
                return false;
            }

            // simdjson 保留重复键、查找时取第一个；改成 jsoncpp 的“后者覆盖”：去重写出后重新解析
            std::vector<std::string> duplicates;
            collect_duplicates(root, "", duplicates);
            if (!duplicates.empty())
            {
                for (size_t i = 0; i < duplicates.size() && i < k_max_dup_logs; ++i)
                {
                    PLOUTUS_LOGW("{} duplicate key {} in {}, the last one wins", k_log_tag, duplicates[i], source);
                }

                if (duplicates.size() > k_max_dup_logs)
                {
                    PLOUTUS_LOGW("{} {} more duplicate keys in {}", k_log_tag, duplicates.size() - k_max_dup_logs, source);
                }

                const std::string deduped = to_json(root);
                std::unique_ptr<simdjson::dom::parser> reparsed(new simdjson::dom::parser());
                err = reparsed->parse(deduped).get(root);
                if (err)
                {
                    error_ = simdjson::error_message(err);
                    return false;
                }
                parser = std::move(reparsed);
            }

            parser_ = std::move(parser);
            root_ = root;
            error_.clear();
            return true;
        }

        bool is_null(const result_t& v)
        {
            const simdjson::error_code err = v.error();
            if (err) return err == simdjson::NO_SUCH_FIELD || err == simdjson::INDEX_OUT_OF_BOUNDS;
            return v.value_unsafe().is_null();
        }

        bool is_object(const result_t& v)
        {
            return !v.error() && v.value_unsafe().is_object();
        }

        bool is_array(const result_t& v)
        {
            return !v.error() && v.value_unsafe().is_array();
        }

        bool is_string(const result_t& v)
        {
            return !v.error() && v.value_unsafe().is_string();
        }

        bool has(const result_t& v, const std::string& key)
        {
            simdjson::dom::object obj;
            if (v.error() || v.value_unsafe().get_object().get(obj)) return false;
            return !obj.at_key(key).error();
        }

        int as_int(const result_t& v, int def)
        {
            element_t e;
            if (!present(v, e)) return def;
            switch (e.type())
            {
                case simdjson::dom::element_type::INT64:
                {
                    const int64_t x = e.get_int64().value_unsafe();
                    if (x < INT_MIN || x > INT_MAX) throw std::runtime_error("json: integer out of int range");
                    return static_cast<int>(x);
                }
                case simdjson::dom::element_type::UINT64:
                {
                    const uint64_t x = e.get_uint64().value_unsafe();
                    if (x > static_cast<uint64_t>(INT_MAX)) throw std::runtime_error("json: integer out of int range");
                    return static_cast<int>(x);
                }
                case simdjson::dom::element_type::DOUBLE:
                {
                    const double d = e.get_double().value_unsafe();
                    if (!(d >= INT_MIN && d <= INT_MAX)) throw std::runtime_error("json: double out of int range");
                    return static_cast<int>(d);
                }
                case simdjson::dom::element_type::BOOL: return e.get_bool().value_unsafe() ? 1 : 0;
                default: throw_type("int");
            }
        }

        int64_t as_int64(const result_t& v, int64_t def)
        {
            element_t e;
            if (!present(v, e)) return def;
            switch (e.type())
            {
                case simdjson::dom::element_type::INT64: return e.get_int64().value_unsafe();
                case simdjson::dom::element_type::UINT64:
                {
                    const uint64_t x = e.get_uint64().value_unsafe();
                    if (x > static_cast<uint64_t>(INT64_MAX)) throw std::runtime_error("json: integer out of int64 range");
                    return static_cast<int64_t>(x);
                }
                case simdjson::dom::element_type::DOUBLE:
                {
                    const double d = e.get_double().value_unsafe();
                    if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0)) throw std::runtime_error("json: double out of int64 range");
                    return static_cast<int64_t>(d);
                }
                case simdjson::dom::element_type::BOOL: return e.get_bool().value_unsafe() ? 1 : 0;
                default: throw_type("int64");
            }
        }

        uint64_t as_uint64(const result_t& v, uint64_t def)
        {
            element_t e;
            if (!present(v, e)) return def;
            switch (e.type())
            {
                case simdjson::dom::element_type::INT64:
                {
                    const int64_t x = e.get_int64().value_unsafe();
                    if (x < 0) throw std::runtime_error("json: negative integer out of uint64 range");
                    return static_cast<uint64_t>(x);
                }
                case simdjson::dom::element_type::UINT64: return e.get_uint64().value_unsafe();
                case simdjson::dom::element_type::DOUBLE:
                {
                    const double d = e.get_double().value_unsafe();
                    if (!(d >= 0.0 && d < 18446744073709551616.0)) throw std::runtime_error("json: double out of uint64 range");
                    return static_cast<uint64_t>(d);
                }
                case simdjson::dom::element_type::BOOL: return e.get_bool().value_unsafe() ? 1 : 0;
                default: throw_type("uint64");
            }
        }

        double as_double(const result_t& v, double def)
        {
            element_t e;
            if (!present(v, e)) return def;
            switch (e.type())
            {
                case simdjson::dom::element_type::INT64: return static_cast<double>(e.get_int64().value_unsafe());
                case simdjson::dom::element_type::UINT64: return static_cast<double>(e.get_uint64().value_unsafe());
                case simdjson::dom::element_type::DOUBLE: return e.get_double().value_unsafe();
                case simdjson::dom::element_type::BOOL: return e.get_bool().value_unsafe() ? 1.0 : 0.0;
                default: throw_type("double");
            }
        }

        bool as_bool(const result_t& v, bool def)
        {
            element_t e;
            if (!present(v, e)) return def;
            switch (e.type())
            {
                case simdjson::dom::element_type::BOOL: return e.get_bool().value_unsafe();
                case simdjson::dom::element_type::INT64: return e.get_int64().value_unsafe() != 0;
                case simdjson::dom::element_type::UINT64: return e.get_uint64().value_unsafe() != 0;
                case simdjson::dom::element_type::DOUBLE: return e.get_double().value_unsafe() != 0.0;
                default: throw_type("bool");
            }
        }

        std::string as_string(const result_t& v, const std::string& def)
        {
            element_t e;
            if (!present(v, e)) return def;
            switch (e.type())
            {
                case simdjson::dom::element_type::STRING: return std::string(e.get_string().value_unsafe());
                case simdjson::dom::element_type::BOOL: return e.get_bool().value_unsafe() ? "true" : "false";
                case simdjson::dom::element_type::INT64: return std::to_string(e.get_int64().value_unsafe());
                case simdjson::dom::element_type::UINT64: return std::to_string(e.get_uint64().value_unsafe());
                case simdjson::dom::element_type::DOUBLE: return format_double(e.get_double().value_unsafe());
                default: throw_type("string");
            }
        }

        std::vector<std::string> member_names(const result_t& v)
        {
            std::vector<std::string> result;
            element_t e;
            if (!present(v, e)) return result;

            simdjson::dom::object obj;
            if (e.get_object().get(obj)) throw std::runtime_error("json: member_names requires an object");
            for (const auto& kv : members(obj)) result.emplace_back(kv.first);
            return result;
        }

        std::vector<element_t> items(const result_t& v)
        {
            std::vector<element_t> result;
            element_t e;
            if (!present(v, e)) return result;

            simdjson::dom::object obj;
            simdjson::dom::array arr;
            if (!e.get_array().get(arr))
            {
                result.reserve(arr.size());
                for (const element_t& item : arr) result.push_back(item);
            }
            else if (!e.get_object().get(obj))
            {
                for (const auto& kv : members(obj)) result.push_back(kv.second);
            }
            return result;
        }

        size_t size(const result_t& v)
        {
            element_t e;
            if (!present(v, e)) return 0;

            simdjson::dom::object obj;
            simdjson::dom::array arr;
            if (!e.get_array().get(arr)) return arr.size();

            if (!e.get_object().get(obj)) return members(obj).size();
            return 0;
        }

        std::string to_json(const result_t& v, bool styled)
        {
            std::string out;
            if (v.error())
            {
                out = "null";
            }
            else
            {
                write_element(out, v.value_unsafe(), styled, 0);
            }

            if (styled) out += '\n';
            return out;
        }

        std::string merged_json(const result_t& base, const result_t& overlay)
        {
            simdjson::dom::object a;
            simdjson::dom::object b;
            const bool both_objects = !base.error() && !overlay.error() && !base.value_unsafe().get_object().get(a) && !overlay.value_unsafe().get_object().get(b);
            if (!both_objects) return to_json(base);

            std::string out;
            write_merged(out, a, b);
            return out;
        }

        void writer_t::before_value()
        {
            if (after_key_)
            {
                after_key_ = false;
                return;
            }

            if (first_.empty()) return;

            if (!first_.back()) out_ += ',';
            first_.back() = false;
        }

        writer_t& writer_t::begin_object()
        {
            before_value();
            out_ += '{';
            first_.push_back(true);
            return *this;
        }

        writer_t& writer_t::end_object()
        {
            if (!first_.empty()) first_.pop_back();
            out_ += '}';
            return *this;
        }

        writer_t& writer_t::begin_array()
        {
            before_value();
            out_ += '[';
            first_.push_back(true);
            return *this;
        }

        writer_t& writer_t::end_array()
        {
            if (!first_.empty()) first_.pop_back();
            out_ += ']';
            return *this;
        }

        writer_t& writer_t::key(const std::string& name)
        {
            before_value();
            append_quoted(out_, name);
            out_ += ':';
            after_key_ = true;
            return *this;
        }

        writer_t& writer_t::null()
        {
            before_value();
            out_ += "null";
            return *this;
        }

        writer_t& writer_t::value(bool v)
        {
            before_value();
            out_ += v ? "true" : "false";
            return *this;
        }

        writer_t& writer_t::value(double v)
        {
            before_value();
            append_double(out_, v);
            return *this;
        }

        writer_t& writer_t::value(const char* v)
        {
            if (!v) return null();
            before_value();
            append_quoted(out_, v);
            return *this;
        }

        writer_t& writer_t::value(const std::string& v)
        {
            before_value();
            append_quoted(out_, v);
            return *this;
        }

        writer_t& writer_t::int_value(int64_t v)
        {
            before_value();
            out_ += std::to_string(v);
            return *this;
        }

        writer_t& writer_t::uint_value(uint64_t v)
        {
            before_value();
            out_ += std::to_string(v);
            return *this;
        }
    } // namespace json
} // namespace ploutus
