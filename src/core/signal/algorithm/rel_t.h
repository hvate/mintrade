/*
 * 2026 Hvate
 * All rights reserved.
 *
 * rel_t — Relative 因子：主力合约与 dep 合约最新价的 beta 调整价差。
 * signals.conf var=rel，需 port/dep/beta。详见 README §4.3。
 */
#ifndef __PLOUTUS_SIGNAL_REL_T_
#define __PLOUTUS_SIGNAL_REL_T_

#include "datum_t.h"
#include "algorithm_i.h"
#include "protobuf/market_data_t.pb.h"

#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            /*
             * Relative 因子：主合约与 dep 合约 beta 调整价差；需双合约 PUB_MKT。
             * src_datum_ / dep_datum_ 均就绪后 get_val。
             */
            class rel_t final : public algorithm_i
            {
                public:
                    /*
                     * @param src_contract  主合约（port）
                     * @param beta          dep 价格权重
                     * @param seconds       len 秒；双窗口 keep_extra=1
                     * @param pwr           价差幂变换
                     * @param src_ticksize  主合约 tick 归一化
                     * @param dep_ticksize  依赖合约 tick 归一化
                     */
                    rel_t(std::string src_contract, double beta, uint64_t seconds, pwr_func_t pwr, double src_ticksize, double dep_ticksize);

                    /*
                     * 按 contract 分流：主合约写 src_datum_，其余写 dep_datum_（last/ticksize）。
                     * 无效 md 跳过。
                     */
                    virtual void process(const protobuf::market_data_t& md) override;

                    /* src_datum_ 与 dep_datum_ 均 is_ready()。 */
                    virtual bool is_ready() override
                    {
                        return src_datum_.is_ready() && dep_datum_.is_ready();
                    }

                    /* beta 调整后的主/依赖价差经 pwr_；双窗口非空且就绪后计算。 */
                    virtual double get_val() override;

                private:
                    std::string src_contract_;  // 主合约（port）；与 md.contract 匹配写 src_datum_
                    double beta_;               // dep 价格权重；beta 调整价差
                    datum_t<> src_datum_;       // 主合约 last/ticksize 窗口；keep_extra=1
                    datum_t<> dep_datum_;       // 依赖合约窗口；双窗均就绪才 get_val
                    pwr_func_t pwr_;            // 价差幂变换
                    double src_ticksize_;       // 主合约 tick 归一化
                    double dep_ticksize_;       // 依赖合约 tick 归一化
            };
        }
    }
}

#endif
