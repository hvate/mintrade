/* 2014 Zhenyu Wu
 * All rights reserved.
 */

#ifndef __C_MOD_EXPORT_H__
#define __C_MOD_EXPORT_H__

#ifdef __GNUC__
#define C_MOD_API __attribute__ ((visibility ("default")))
#else
#define C_MOD_API __declspec(dllexport)
#endif

#endif
