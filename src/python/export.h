/*
 * 2026 Hvate
 * All rights reserved.
 *
 * export — C ABI 导出宏 C_MOD_API：符号设为默认可见，供 Python 经 ctypes 加载。
 */
#ifndef __C_MOD_EXPORT_H__
#define __C_MOD_EXPORT_H__

#define C_MOD_API __attribute__ ((visibility ("default")))

#endif
