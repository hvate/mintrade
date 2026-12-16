/*
 * 2026 Hvate
 * All rights reserved.
 *
 * 单测程序在 -fsanitize=thread 构建下内置的 TSan 抑制规则：直接跑 ./ut 即生效，不用设 TSAN_OPTIONS。
 * 非 TSan 构建时本文件为空。
 *
 * 只放确认过的误报，每条写明原因；TSan 报出的其余告警一律当真问题处理。
 */

#if defined(__SANITIZE_THREAD__)
#define PLOUTUS_UT_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define PLOUTUS_UT_TSAN 1
#endif
#endif

#ifdef PLOUTUS_UT_TSAN
extern "C" const char* __tsan_default_suppressions()
{
    return
        // glibc 的 mktime / localtime_r 内部调 tzset，由 libc 自己的 tzset_lock 串行；
        // libc 没有插桩，TSan 看不到这把锁，只看到 tzset_internal 里 strdup / free 时区字符串，
        // 于是把两个线程同时 mktime 报成数据竞争（md_merger 测试：主线程造时间戳，行情线程解析 UpdateTime）。
        // 仓库里没有任何地方运行时改 TZ 环境变量，不存在真正的竞争。
        "race:tzset_internal\n";
}
#endif
