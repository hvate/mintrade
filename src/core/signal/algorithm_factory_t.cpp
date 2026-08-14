/*
 * 2026 Hvate
 * All rights reserved.
 *
 * algorithm_factory_t 实现 — 配置字符串 → 函数对象 → algorithm_* 构造。
 *
 * 在整条 Signal 链路中的位置：
 *   signals.conf → signal_parser_t::get_* / symbol_parser_t::get_*
 *   → 本文件 create() 按 var 分派
 *   → calc_t 每 tick 驱动 algorithm::process / get_val。
 *
 * 本文件职责：
 *   1. 匿名命名空间：calc / pwr / post / field / weight 的具体函数与 _get_* 解析器；
 *   2. create()：12 路 var 分支，向各 *_t 注入与 signals.conf 一致的依赖。
 *
 * post_func_t（mode）签名：(newest, oldest, sum, size) → double，定义见 algorithm_i.h。
 * calc_func_t / pwr_func_t / field_func_t / weight_func_t / tv_pwr_func_t 亦同。
 *
 * 详见 algorithm/README.md §2.2（calc→pwr→mode 流水线）、§3（因子一览）、datum_t.h。
 */

#include "algorithm/bv_t.h"
#include "algorithm/tv_t.h"
#include "algorithm/vi_t.h"
#include "algorithm/wd_t.h"
#include "algorithm/dv_t.h"
#include "algorithm/ov_t.h"
#include "algorithm/do_t.h"
#include "algorithm/ts_t.h"
#include "algorithm/bd_t.h"
#include "algorithm/bo_t.h"
#include "algorithm/rel_t.h"
#include "algorithm/ret_t.h"
#include "algorithm_factory_t.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"

using namespace ploutus::signal;
using namespace ploutus::signal::algorithm;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::market_data_t;

namespace
{
    /**
     * tv calc=TYPE：按本 tick 成交均价相对上一 mid 的方向给成交量加权。
     * vol_diff==0 → (0,0)；均价>mid → (+vol_diff,|vol_diff|)；均价<mid → 负向。
     * 返回 (带符号权重, 绝对权重)，供 tv_t 累积后算 sqrt(v1/v2)。
     */
    std::pair<double, double> _type(double lastprice, double avg_px, double previous_mid_px, double vol_diff)
    {
        if (vol_diff == 0.0)
        {
            return std::make_pair(0.0, 0.0);
        }

        double weight = 0.0;
        if (avg_px > previous_mid_px)
        {
            weight = vol_diff;
        }
        else if (avg_px < previous_mid_px)
        {
            weight = -vol_diff;
        }

        return std::make_pair(weight, std::abs(weight));
    }

    /**
     * tv calc=PXDIFF：有成交时权重为 (lastprice, avg_px)，供窗口内累积价差。
     * vol_diff==0 时返回 (0,0)，与 TYPE 一致跳过无成交 tick。
     */
    std::pair<double, double> _pxdiff(double lastprice, double avg_px, double previous_mid_px, double vol_diff)
    {
        if (vol_diff == 0.0)
        {
            return std::make_pair(0.0, 0.0);
        }

        return std::make_pair(lastprice, avg_px);
    }

    /** bv calc=RATIO：v1/v2 再除以 tick（盘口有效 spread tick，见 bv_t）。 */
    double _ratio(double v1, double v2, double tick)
    {
        return v1 / v2 / tick;
    }

    /** bv calc=DIFF：(v1−v2)/tick，量差按 spread tick 归一。 */
    double _diff(double v1, double v2, double tick)
    {
        return (v1 - v2) / tick;
    }

    /** pwr=LINEAR：中间量原样透传。 */
    double _linear(double v)
    {
        return v;
    }

    /**
     * pwr=SQRT：保留符号的开方；负数对 |v| 开方后取负。
     * 用于压缩大中间量，避免极值主导窗口。
     */
    double _sqrt(double v)
    {
        return v < 0 ? -std::sqrt(-v) : std::sqrt(v);
    }

    /**
     * pwr=LOG：对 |v|>1 取自然对数（负数同理取负 log）；|v|≤1 返回 0，避免 log(0) 与近零爆炸。
     * rel 因子工厂固定使用本函数，忽略配置中的 pwr。
     */
    double _log(double v)
    {
        if (v < 1 && v >= 0)
        {
            return 0.0;
        }
        else if (v > -1 && v <= 0)
        {
            return 0.0;
        }
        else
        {
            return v < 0 ? -std::log(-v) : std::log(v);
        }
    }

    /**
     * bv/bd 配 pwr=LOG 时使用 log(√|v|)（非普通 log）；v==0 或 |v|≤1 返回 0。
     * do 因子在 create() 中写死注入本函数，不可通过配置更换 pwr。
     */
    double _log_sqrt(double v)
    {
        if (v == 0.0)
        {
            return 0.0;
        }

        if (v < 1 && v >= 0)
        {
            return 0.0;
        }
        else if (v > -1 && v <= 0)
        {
            return 0.0;
        }
        else
        {
            return v < 0 ? -std::log(std::sqrt(-v)) : std::log(std::sqrt(v));
        }
    }
 
    /** tv PXDIFF + LINEAR：窗口累积 (last,avg) 差分后除以 ticksize。 */
    double _linear_tv_pxdiff(double v1, double v2, double tick)
    {
        return _linear((v1-v2)/tick);
    }

    /** tv PXDIFF + SQRT：同上差分再 _sqrt。 */
    double _sqrt_tv_pxdiff(double v1, double v2, double tick)
    {
        return _sqrt((v1-v2)/tick);
    }

    /** tv PXDIFF + LOG：同上差分再 _log_sqrt。 */
    double _log_sqrt_tv_pxdiff(double v1, double v2, double tick)
    {
        return _log_sqrt((v1-v2)/tick);
    }
  
    /**
     * tv calc=TYPE 的聚合：sqrt(v1/v2)；分母 v2==0 时返回 0（无成交方向量）。
     * TYPE 模式不使用 signals.conf 的 mode 字段。
     */
    double _sqrt_tv_type(double v1, double v2, double tick)
    {
        if (v1 == 0.0 || v2 == 0.0)
        {
            return 0.0;
        }

        return _sqrt(v1/v2);
    }

    /** mode=SELF：窗口就绪后只取最新样本，不看历史变化。 */
    double _self(double newest, double, double, size_t)
    {
        return newest;
    }

    /**
     * mode=SHIFT：最新 − 最旧；需 datum_t keep_extra=1 在队首多留锚点样本。
     * bd_t 在工厂侧写死使用本函数，忽略配置 mode。
     */
    double _shift(double newest, double oldest, double, size_t)
    {
        return newest - oldest;
    }

    /**
     * mode=AVG：最新 − 窗口内样本均值（sum/size，含最新 tick）。
     * 用于衡量当前水平相对近期平均的偏离。
     */
    double _avg(double newest, double, double sum, size_t size)
    {
        return newest - sum / size;
    }

    /** field=lastprice：从行情取最新成交价。 */
    double _lastprice(const market_data_t& md)
    {
        return md.lastprice();
    }

    /** field=mid：买一卖一中间价，用于 return/vi/wd/ts 等。 */
    double _mid(const market_data_t& md)
    {
        return (md.bid(0).price() + md.ask(0).price())/2;
    }

    /**
     * 解析 signals.conf 的 field → field_func_t。
     * 未知 field：PLOUTUS_UNREACHABLE（依赖 signal_parser_t 配置校验）。
     */
    field_func_t _get_field(const std::string& signal)
    {
        auto field = signal_parser_t::get_field(signal);
        if (field == "lastprice")
        {
            return _lastprice;
        }

        if (field == "mid")
        {
            return _mid;
        }

        PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown field {} for signal {}", field, signal);
    }

    /**
     * 解析 calc → calc_func_t，供 bv 等盘口量因子。
     * 仅支持 DIFF / RATIO；TYPE / PXDIFF 走 _get_weight / _get_tv_pwr_from_calc。
     */
    calc_func_t _get_calc(const std::string& signal)
    {
        auto calc = signal_parser_t::get_calc(signal);
        if (calc == "RATIO")
        {
            return _ratio;
        }

        if (calc == "DIFF")
        {
            return _diff;
        }

        PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown calc {} for signal {}", calc, signal);
    }

    /**
     * tv 专用：calc=TYPE / PXDIFF → weight_func_t（每 tick 产出带符号权重对）。
     */
    weight_func_t _get_weight(const std::string& signal)
    {
        auto calc = signal_parser_t::get_calc(signal);
        if (calc == "TYPE")
        {
            return _type;
        }

        if (calc == "PXDIFF")
        {
            return _pxdiff;
        }

        PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown tv calc {} for signal {}", calc, signal);
    }

    /**
     * tv 窗口满后的聚合函数：TYPE → _sqrt_tv_type；PXDIFF 再按 pwr 选 LINEAR/SQRT/LOG。
     */
    tv_pwr_func_t _get_tv_pwr_from_calc(const std::string& signal)
    {
        auto calc = signal_parser_t::get_calc(signal);
        if (calc == "TYPE")
        {
            return _sqrt_tv_type;
        }

        if (calc == "PXDIFF")
        {
	        auto pwr = signal_parser_t::get_pwr(signal);
            if (pwr == "SQRT")
	        {
	            return _sqrt_tv_pxdiff;
	        }

	        if (pwr == "LOG")
	        {
	            return _log_sqrt_tv_pxdiff;
	        }

	        if (pwr == "LINEAR")
	        {
	            return _linear_tv_pxdiff;
	        }
        }

        PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown tv pwr/calc for signal {}", signal);
    }

    /**
     * 解析 pwr → pwr_func_t（单参数中间量变换）。
     * rel 忽略配置，固定 _log；bv/bd 配 LOG 时用 _log_sqrt 而非 _log。
     */
    pwr_func_t _get_pwr(const std::string& signal)
    {
        if (signal_parser_t::get_var(signal) == "rel")
        {
            return _log;
        }

        auto pwr = signal_parser_t::get_pwr(signal);
        if (pwr == "SQRT")
        {
            return _sqrt;
        }

        if (pwr == "LOG")
        {
            if (signal_parser_t::get_var(signal) == "bv" || signal_parser_t::get_var(signal) == "bd")
            {
                return _log_sqrt;
            }
            else
            {
                return _log;
            }
        }

        if (pwr == "LINEAR")
        {
            return _linear;
        }

        PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown pwr {} for signal {}", pwr, signal);
    }

    /**
     * 解析 mode → post_func_t（SELF / SHIFT / AVG）。
     * 与 _get_keep_extra 配合：SHIFT 时 keep_extra=1，窗口多留 1 个最旧样本供 _shift 做首尾差分。
     */
    post_func_t _get_post(const std::string& signal)
    {
        auto mode = signal_parser_t::get_mode(signal);
        if (mode == "SELF")
        {
            return _self;
        }

        if (mode == "SHIFT")
        {
            return _shift;
        }

        if (mode == "AVG")
        {
            return _avg;
        }

        PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown mode {} for signal {}", mode, signal);
    }
    
    /**
     * datum_t 队首额外保留样本数：mode==SHIFT → 1，否则 0。
     * return/dv/ov/do/bd/rel 等在各自 *_t 构造里写死 keep_extra=1，不经此函数。
     */
    size_t _get_keep_extra(const std::string& signal)
    {
        return (signal_parser_t::get_mode(signal) == "SHIFT" ? 1 : 0);
    }
} // namespace

/**
 * 按 var 分派 12 种因子算法；各分支从 signal_parser_t / symbol_parser_t 取参并注入上节函数对象。
 * 未知 var：PLOUTUS_UNREACHABLE（calc_t 不应收到非法信号名）。
 */
std::shared_ptr<algorithm_i> algorithm_factory_t::create(const std::string& signal)
{
    if (signal_parser_t::get_var(signal) == "bv")
    {
        // 盘口买一/卖一量 + calc/pwr/mode 全可配
        return std::shared_ptr<algorithm_i>(
                new bv_t(
                    _get_calc(signal),
                    _get_pwr(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "rel")
    {
        // 主力 vs dep 相对价差；pwr 固定 log，双合约各 keep_extra=1（在 rel_t 内）
        return std::shared_ptr<algorithm_i>(
                new rel_t(
                    symbol_parser_t::get_contract(signal_parser_t::get_port(signal)),
                    signal_parser_t::get_beta(signal),
                    signal_parser_t::get_len(signal),
                    _get_pwr(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal)),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_dep(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "return")
    {
        // 窗口首尾价格对数收益 ×1000；无 calc/pwr/mode，keep_extra=1 在 ret_t 内
         return std::shared_ptr<algorithm_i>(
                new ret_t(
                    _get_field(signal),
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "tv")
    {
        // 成交方向 TYPE 或价差累积 PXDIFF；用 multiplier/ticksize，无 mode
        return std::shared_ptr<algorithm_i>(
                new tv_t(
                    _get_weight(signal),
                    _get_tv_pwr_from_calc(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_multiplier(signal_parser_t::get_port(signal)),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "vi")
    {
        // 两阶段波动率：std 秒算逐 tick 标准差，len 秒再 mode 聚合
        return std::shared_ptr<algorithm_i>(
                new vi_t(
                    _get_field(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    signal_parser_t::get_std(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "wd")
    {
        // 现价相对盘口量加权均价的偏离，再 mode 聚合
        return std::shared_ptr<algorithm_i>(
                new wd_t(
                    _get_field(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "dv")
    {
        // 短窗 vs 3×len 长窗成交量增量比；keep_extra=1 在 dv_t 内，无 pwr/mode
        return std::shared_ptr<algorithm_i>(
                new dv_t(
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "ov")
    {
        // 持仓量变化 / 同期成交量变化；双窗 len 秒，keep_extra=1 在 ov_t 内
        return std::shared_ptr<algorithm_i>(
                new ov_t(
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "do")
    {
        // 持仓短长窗差分后经 log_sqrt；pwr 写死 _log_sqrt，不可配置
        return std::shared_ptr<algorithm_i>(
                new do_t(
                    _log_sqrt,
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "ts")
    {
        // 价格动量除以盘口 skew，支持 field/pwr/mode
        return std::shared_ptr<algorithm_i>(
                new ts_t(
                    _get_field(signal),
                    _get_pwr(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "bd")
    {
        // 买一/卖一量比值的窗口 SHIFT + pwr；post 写死 _shift，keep_extra=1 在 bd_t 内，配置 mode 无效
        return std::shared_ptr<algorithm_i>(
                new bd_t(
                    _get_pwr(signal),
                    _shift,
                    signal_parser_t::get_len(signal)));
    }
    else if (signal_parser_t::get_var(signal) == "bo")
    {
        // 买卖价差（tick 归一）的 mode 聚合
        return std::shared_ptr<algorithm_i>(
                new bo_t(
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else
    {

    }
    PLOUTUS_UNREACHABLE("algorithm_factory_t: unknown var {} for signal {}", signal_parser_t::get_var(signal), signal);
}
