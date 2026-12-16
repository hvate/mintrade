/*
 * 2026 Hvate
 * All rights reserved.
 *
 * algorithm_i — 因子算法抽象接口与工厂函数类型定义。
 *
 * 每 tick：process(md) 写入 datum_t 窗口 → is_ready() → get_val() 输出标量。
 * calc_func_t / pwr_func_t / post_func_t 等由 algorithm_factory_t 按 signals.conf 注入。
 * 详见同目录 README.md。
 */
#ifndef __PLOUTUS_SIGNAL_ALGORITHM_ALGORITHM_I__
#define __PLOUTUS_SIGNAL_ALGORITHM_ALGORITHM_I__

#include "protobuf/market_data_t.pb.h"

#include <utility>
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            using pwr_func_t    = std::function<double(double)>;
            using calc_func_t   = std::function<double(double, double, double)>;
            using tv_pwr_func_t = std::function<double(double, double, double)>;
            using post_func_t   = std::function<double(double, double, double, size_t)>;
            using field_func_t  = std::function<double(const protobuf::market_data_t&)>;
            using weight_func_t = std::function<std::pair<double, double>(double, double, double, double)>;

            /* 12 种具体算法（bv/rel/return/…）的公共基类。 */
            class algorithm_i
            {
                public:
                    /* 空实现；子类在 process 中持有 datum_t 窗口。 */
                    algorithm_i();
                    /* 虚析构：algorithm_factory_t::create 返回的是 shared_ptr<algorithm_i>。 */
                    virtual ~algorithm_i();

                    /*
                     * 窗口是否已填满，可安全调用 get_val()。
                     * 各子类通常委托 datum_t::is_ready()；rel_t/vi_t 需多窗口同时就绪。
                     */
                    virtual bool is_ready() = 0;

                    /*
                     * 输出当前因子标量；调用方须先 is_ready()==true。
                     * @return 因子值；窗口空或未就绪时子类可能返回 NAN（部分实现 assert）。
                     */
                    virtual double get_val() = 0;

                    /*
                     * 每 tick 入口：校验 md 有效后写入内部 datum_t 窗口。
                     * 副作用：push 样本、可能首次置 ready_、clean_oldest 弹出过期 front。
                     * 无效 tick（如盘口不全）时多数子类直接 return，不修改窗口。
                     */
                    virtual void process(const protobuf::market_data_t& md) = 0;
            };
        }
    }
}
#endif
