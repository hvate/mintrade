/*
 * 2026 Hvate
 * All rights reserved.
 *
 * gbk_to_utf8 — 柜台 / 行情 SDK 的中文文本（CTP 等 FTDC 系的 ErrorMsg、StatusMsg 都是 GBK）转成 UTF-8 再写日志。
 *   - 纯 ASCII 原样返回，不调 iconv。
 *   - 用 iconv 按 GB18030（GBK 的超集）转换；每个线程一个转换句柄，第一次用时打开、线程结束时关闭，不加锁。
 *   - 系统缺转换模块（iconv_open 失败）或文本不是合法 GBK 时原样返回，不抛异常。
 * 只用在出错 / 登录等低频路径上，不要放进行情和报单的热路径。
 */
#ifndef __PLOUTUS_UTILS_GBK_TO_UTF8__
#define __PLOUTUS_UTILS_GBK_TO_UTF8__

#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

namespace ploutus
{
    namespace utils
    {
        /* GBK / GB18030 文本转 UTF-8；纯 ASCII、转换失败时返回原文。 */
        std::string gbk_to_utf8(std::string_view text);

        /* SDK 的定长 char 数组字段：最多读 N 个字节，柜台没写 '\0' 也不越界。 */
        template <std::size_t N>
        std::string gbk_to_utf8(const char (&text)[N])
        {
            return gbk_to_utf8(std::string_view(text, ::strnlen(text, N)));
        }
    } // namespace utils
} // namespace ploutus

#endif
