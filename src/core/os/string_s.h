/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strcpy_s — 平台字符串拷贝函数指针（运行时注入）。
 */
#ifndef __PLOUTUS_OS_STRING_S_H__
#define __PLOUTUS_OS_STRING_S_H__

extern char *(*strcpy_s)(char*, const char*);

#endif
