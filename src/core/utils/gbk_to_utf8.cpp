/*
 * 2026 Hvate
 * All rights reserved.
 *
 * gbk_to_utf8.cpp — 用 iconv 把 GBK 文本转成 UTF-8，每个线程一个转换句柄。
 */

#include "gbk_to_utf8.h"

#include <iconv.h>

namespace ploutus
{
    namespace utils
    {
    namespace
    {
        const iconv_t k_invalid = reinterpret_cast<iconv_t>(-1);

        // 线程内复用的转换句柄；打不开时记成无效，之后直接返回原文，不再反复尝试
        struct converter_t
        {
            iconv_t handle = iconv_open("UTF-8", "GB18030");

            ~converter_t()
            {
                if (handle != k_invalid) iconv_close(handle);
            }
        };

        bool is_ascii(const std::string_view text)
        {
            for (const char c : text)
            {
                if (static_cast<unsigned char>(c) >= 0x80) return false;
            }
            return true;
        }
    } // namespace

        std::string gbk_to_utf8(const std::string_view text)
        {
            if (is_ascii(text)) return std::string(text);

            thread_local converter_t converter;
            if (converter.handle == k_invalid) return std::string(text);

            // 上一次转换失败可能留下移位状态，先复位
            iconv(converter.handle, nullptr, nullptr, nullptr, nullptr);

            // GBK 双字节转 UTF-8 最多 3 字节，GB18030 四字节转 UTF-8 最多 4 字节：两倍足够
            std::string out(text.size() * 2, '\0');
            char* in_ptr = const_cast<char*>(text.data());
            std::size_t in_left = text.size();
            char* out_ptr = out.data();
            std::size_t out_left = out.size();
            if (iconv(converter.handle, &in_ptr, &in_left, &out_ptr, &out_left) == static_cast<std::size_t>(-1)) return std::string(text);

            out.resize(out.size() - out_left);
            return out;
        }
    } // namespace utils
} // namespace ploutus
