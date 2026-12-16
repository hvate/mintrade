/*
 * 2026 Hvate
 * All rights reserved.
 *
 * string_s — strcpy_s 函数指针的默认值：标准 strcpy。
 */

#include <cstring>

char *(*strcpy_s)(char*, const char*) = &strcpy;
