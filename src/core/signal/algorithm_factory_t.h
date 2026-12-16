/*
 * 2026 Hvate
 * All rights reserved.
 *
 * algorithm_factory_t — Signal 因子算法的静态工厂。
 *
 * 在整条 Signal 链路中的位置：
 *   signals.conf（"signal" 段 JSON）→ conf_t
 *   → signal_parser_t / symbol_parser_t 按信号名读参
 *   → calc_t::imp_t 构造时 create(signal_name)
 *   → 按 var 分派 algorithm_* 具体类
 *   → 每 tick process() → is_ready() → get_val() → calc_t PUB_SIG。
 *
 * 配置关联（signals.conf）：
 *   - var：12 种因子（bv/rel/return/tv/vi/wd/dv/ov/do/ts/bd/bo），决定 create() 分支；
 *   - calc / pwr / mode / field / len / std / beta / port / dep 等由 signal_parser_t 提供；
 *   - ticksize / multiplier / contract 由 symbol_parser_t 从 symbol_list.conf 解析。
 *
 * 函数 typedef（calc_func_t、pwr_func_t、post_func_t、field_func_t 等）定义在
 * algorithm/algorithm_i.h；本工厂在 .cpp 匿名命名空间内绑定配置字符串到具体函数对象。
 *
 * 详见 algorithm/README.md §1.2、§2.2，datum_t.h（keep_extra / mode 与窗口语义）。
 */
#ifndef __PLOUTUS_SIGNAL_ALGORITHM_FACTORY_T__
#define __PLOUTUS_SIGNAL_ALGORITHM_FACTORY_T__

#include "algorithm/algorithm_i.h"

#include <string>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        /*
         * 按 signals.conf 配置实例化 algorithm_* 因子算法。
         *
         * create(signal)：读取 JSON 中的 var，注入 calc/pwr/mode/field 等函数指针
         * 与 len、ticksize 等标量，返回 shared_ptr<algorithm_i> 供 calc_t 持有。
         * 订阅入口先用 is_supported 检查，不支持的配置回拒绝 ACK，不进 calc_t。
         *
         * 示例（bv，len=1s，SHIFT）：
         *   "rb_bv_DIFF_LINEAR_SHIFT_1s" → bv_t(_diff, _linear, _shift, keep_extra=1, len=1, ticksize)
         */
        class algorithm_factory_t
        {
            public:
                /*
                 * @param signal 信号名（与 conf "signal" 段 key 一致；参数以 JSON 为准，非从名字解析）
                 * @return 对应 var 的算法实例；配置不支持时 PLOUTUS_UNREACHABLE（Debug/Release 均终止）——
                 *         调用前须已用 is_supported 检查
                 */
                static std::shared_ptr<algorithm::algorithm_i> create(const std::string& signal);

                /*
                 * 配置能否建出算法：var、field、calc、pwr、mode 都认识，rel 有 dep，用到的 ticksize / multiplier 为正。
                 * 不支持时记错误日志说明哪一项。调用前须已通过 signal_parser_t::is_valid。
                 * @param signal 信号名
                 */
                static bool is_supported(const std::string& signal);

                /*
                 * 同 create，配置不支持时返回空（记错误日志）。
                 * @param signal 信号名
                 */
                static std::shared_ptr<algorithm::algorithm_i> try_create(const std::string& signal);
        };
    }
}

#endif
