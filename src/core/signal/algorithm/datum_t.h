/*
 * 2026 Hvate
 * All rights reserved.
 *
 * datum_t — Signal 因子算法层的时间滚动样本窗口。
 *
 * 在整条 Signal 链路中的位置：
 *   market_data tick → calc_t::recv(MKT_DATA) → algorithm_*::process()
 *   → 本类 add() 累积样本 → is_ready()==true → algorithm_*::get_val()
 *   → calc_t 写入 signal_t 并 PUB_SIG → 策略 regression_t 加权消费。
 *
 * 配置关联（signals.conf）：
 *   - len（秒）：构造参数 secs，内部换算为 nanos_（交易所时间戳纳秒宽度）。
 *   - mode（SELF / SHIFT / AVG）：不直接传入 datum_t，但决定 keep_extra 与 get_val 后处理：
 *       · SHIFT → algorithm_factory_t::_get_keep_extra 返回 1，窗口多留 1 个最旧样本供首尾差分；
 *       · AVG   → keep_extra=0，get_val 通过 post_func 使用 get_sum()/get_size() 算均值；
 *       · SELF  → keep_extra=0，get_val 只取 back().val。
 *   部分算法（return、dv、ov、do、bd、rel）在代码里写死 keep_extra=1，语义等同 SHIFT。
 *
 * 详见同目录 README.md §2.1、algorithm_factory_t.cpp::_get_keep_extra / _get_post。
 */
#ifndef __PLOUTUS_SIGNAL_DATUM_T__
#define __PLOUTUS_SIGNAL_DATUM_T__

#include <ploutus/log/logger_t.h>
#include <ploutus/time/calendar_time_t.h>

#include <cmath>
#include <deque>
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * 默认样本结构：交易所时间戳 + 标量中间量。
             *
             * 何时使用：
             *   - 多数算法（bv、wd、ts、bo、return、vi 的外层窗口等）直接用 datum_t<>（即 T=default_data_t）。
             *   - 每 tick 在 process() 里构造 { md.timestamps().exchange(), sample } 再 add()。
             *
             * tick 流示例（bv_t，len=1s）：
             *   t0: add({1000000000, raw0})  → 窗口 [raw0]，未就绪
             *   t1: add({1005000000, raw1})  → 首尾差 0.5s < 1s，仍未就绪
             *   t2: add({2001000000, raw2})  → 首尾差 ≥ 1s，is_ready()==true，上层可 get_val()
             */
            struct default_data_t
            {
                uint64_t time;  // md.timestamps().exchange()，交易所纳秒时间戳
                double val;     // calc → pwr 后的单 tick 标量中间量，或 field 直接取值
            };

            /*
             * 按交易所时间戳滚动的样本 deque，增量维护 sum_，供各因子算法共享。
             *
             * 模板 T 可扩展样本字段（如 tv_t::data_t 含 cum_val1/2、vi_t::data_t 含 px）。
             *
             * 生命周期（每个 tick）：
             *   1. algorithm::process 构造 data_t，调用 add(d)
             *   2. add 将样本 push_back 到 deque，按 val_func_ 累加 sum_
             *   3. check_ready：若队首与队尾 time 之差 ≥ nanos_，置 ready_=true（此后恒 true）
             *   4. clean_oldest：若已就绪，弹出时间跨度外的最旧样本，同步扣减 sum_
             *   5. calc_t 见 is_ready()==true 时调用 algorithm::get_val()，再 PUB_SIG
             *
             * get_val 侧通常读 back()/front()、get_sum()/get_size()，或由 post_func_t 组合（见 algorithm_factory_t）。
             */
            template <typename T = default_data_t>
            class datum_t
            {
                public:
                    typedef T data_t;

                    /*
                     * 从单个样本提取参与 sum_/mean/var 的标量。
                     * 自定义 T 时若 val 字段语义不同，构造 datum_t 时传入自定义 val_func。
                     */
                    typedef std::function<double(const data_t&)> val_func_t;

                    /* 默认：取 d.val，供 AVG 模式及需要窗口内求和/均值的算法。 */
                    static double default_valfunc(const data_t& d)
                    {
                        return d.val;
                    }

                    /*
                     * 恒返回 0，不累加样本值；窗口仍按 tick 计数、按时间滚动。
                     * 用于 tv_t：get_val 用 cum_val 首尾差分，不依赖 sum_；仅需 get_size() 与 front/back。
                     */
                    static double zero_valfunc(const data_t&)
                    {
                        return 0.0;
                    }

                public:
                    /*
                     * @param secs       signals.conf 的 len（秒），0 表示无时间窗口（见 nanos_==0 分支）
                     * @param keep_extra SHIFT 等多留的最旧样本数；工厂 _get_keep_extra：mode==SHIFT → 1，否则 0；
                     *                   ret_t/dv_t/ov_t/do_t/bd_t/rel_t 等写死 1
                     * @param val_func   default_valfunc（AVG 等）或 zero_valfunc（tv_t 仅计数 tick）
                     */
                    explicit datum_t(uint64_t secs, size_t keep_extra = 0, val_func_t val_func = default_valfunc)
                      : nanos_(time::calendar_time_t::sec2nano(secs)),
                        ready_(nanos_== 0),
                        sum_(0.0),
                        keep_extra_(keep_extra),
                        val_func_(val_func)
                    {
                    }

                    bool empty() const
                    {
                        return datum_.empty();
                    }

                    const data_t& back() const
                    {
                        return datum_.back();
                    }

                    const data_t& front() const
                    {
                        return datum_.front();
                    }

                    /*
                     * 追加一条 tick 样本，副作用顺序固定：
                     *   1. datum_.push_back(d)
                     *   2. sum_ += val_func_(back())   // zero_valfunc 时 sum_ 不变
                     *   3. check_ready()               // 可能首次置 ready_=true
                     *   4. clean_oldest()              // 已就绪时弹出过期 front，并 sum_ -= val_func_(front())
                     */
                    void add(const data_t& d)
                    {
                        datum_.push_back(d);
                        sum_ += val_func_(back());
                        check_ready();
                        clean_oldest();
                    }

                    /*
                     * 窗口是否已「填满」过一次（ latch，不会回 false）。
                     * 精确条件（check_ready）：back().time - front().time >= nanos_（纳秒）；
                     * len==0 时构造即 ready_=true。
                     */
                    bool is_ready() const
                    {
                        return ready_;
                    }

                    /* 窗口内 val_func 标量之和；AVG 的 post_func 用 sum/size；vi_t 外层 post 亦传入 sum。 */
                    double get_sum() const
                    {
                        return sum_;
                    }

                    /* 当前 deque 中样本个数（含 keep_extra 留在队首的锚点样本）。 */
                    size_t get_size() const
                    {
                        return datum_.size();
                    }

                    /* sum / size；等价于 post_func _avg 里的 sum/size（窗口算术均值）。 */
                    double get_mean() const
                    {
                        size_t sz = get_size();
                        return (sz > 0) ? (get_sum() / sz) : 0.0;
                    }

                    /*
                     * 无偏样本方差（除以 n-1）；单样本返回 0。
                     * 主要用途：vi_t 的 raw_datum_（std 秒窗口）对逐 tick 收益率序列算波动，
                     * 调用 get_sample_standard_deviation() 写入外层 datum_。
                     */
                    double get_sample_variance() const
                    {
                        if (get_size() <= 1) return 0.0;

                        double sum = 0.0;
                        auto mean = get_mean();
                        for (auto& d : datum_)
                        {
                            auto diff = val_func_(d) - mean;
                            sum += diff * diff;
                        }

                        return (sum / (get_size()-1));
                    }

                    double get_sample_standard_deviation() const
                    {
                        return std::sqrt(get_sample_variance());
                    }

                    // get_val 侧具体用法（由各 algorithm_* 实现，本类只提供数据）：
                    //
                    // ret_t（keep_extra=1，无 post_func）：
                    //   1000 * log( back().val / front().val )  — 窗口首尾价格比的对数收益。
                    //
                    // bv_t / wd_t / bo_t / ts_t 等（mode=AVG，keep_extra=0）：
                    //   post_func _avg(newest, oldest, sum, size) = newest - sum/size
                    //   与 newest - get_mean() 等价；sum/size 即 get_mean()。
                    //
                    // bv_t 等 mode=SHIFT（keep_extra=1）：
                    //   post_func _shift = back().val - front().val（front 为锚点样本）。
                    //
                    // tv_t（zero_valfunc，keep_extra=0）：
                    //   不用 sum/mean，get_val 用 cum_val 首尾差 + tv_pwr。

                private:
                    /*
                     * 就绪后滑动弹出过期样本，使窗口内时间跨度不超过 len（及 keep_extra 语义）。
                     *
                     * keep_extra==0（SELF/AVG 等）：
                     *   expected_nanos = nanos_ + 1；时间跨度 = back.time - front.time；
                     *   当跨度 ≥ expected_nanos 且 size > 1 时 pop front。
                     *
                     * keep_extra==1（SHIFT 或 ret_t 等）：
                     *   expected_nanos = nanos_；
                     *   时间跨度 = back.time - datum_[1].time（datum_[0] 为锚点，不参与跨度计算）；
                     *   当跨度 ≥ nanos_ 且 size > keep_extra+1（即 >2）时 pop front。
                     *
                     * SHIFT 小例（len=1s，keep_extra=1，tick 每秒一条）：
                     *   就绪后 deque 形如 [锚点@t0, ..., 最新@tN]，有效区间从 datum_[1] 到 back 约 1 秒；
                     *   post_func _shift 用 back.val - front.val；front 即多留的最旧锚点。
                     *
                     * len==0（nanos_==0）：无时间窗口，只保留最新一条，其余 pop 并扣 sum_。
                     */
                    void clean_oldest()
                    {
                        if (datum_.empty() || !is_ready()) return;

                        // instant / 无窗口：每 add 后只留最新一条
                        if (nanos_ == 0)
                        {
                            while (get_size() > 1)
                            {
                                sum_ -= val_func_(front());
                                datum_.pop_front();
                            }
                            return;
                        }

                        const auto expected_nanos = nanos_ + (keep_extra_ == 0 ? 1 : 0);
                        while ((get_size() > keep_extra_ + 1) && ((back().time - datum_[keep_extra_].time) >= expected_nanos))
                        {
                            sum_ -= val_func_(front());
                            datum_.pop_front();
                        }
                    }

                    /* 首次满足「队首尾交易所时间差 ≥ nanos_」时置 ready_=true。 */
                    void check_ready()
                    {
                        if (is_ready()) return;

                        if ((back().time - front().time) >= nanos_) ready_ = true;
                    }

                private:
                    uint64_t nanos_;              // len 秒 → 纳秒；0 表示 instant 模式（构造即 ready，只留 1 条）
                    std::deque<data_t> datum_;    // 按到达顺序的样本队列；front 最旧，back 最新
                    bool ready_;                  // 是否至少一次满足时间窗口宽度（ latch）
                    double sum_;                  // val_func 增量和；AVG post、vi 外层 post 使用；zero_valfunc 恒为 0
                    const size_t keep_extra_;     // 队首额外保留样本数；SHIFT 时为 1，供 back-front 差分锚点
                    const val_func_t val_func_;   // 提取标量参与 sum/stat；default_valfunc 或 zero_valfunc（tv_t）
            };
        }
    }
}

#endif
