/*
 * 2026 Hvate
 * All rights reserved.
 *
 * pricer_mode_t — regression_t 的交易模式（pricer_type）接口。
 *
 * regression_t 只做各模式共用的部分：收消息、行情 / 因子 / 时段 / 涨跌停状态、风控、订单责任链；
 * 每个 pricer_type 的参数读取与交易逻辑放在 modes/ 下各自的类里，经这里的钩子被调用：
 *
 *   init        读本模式参数，设 stat_.use_signal / use_bigsig / use_losswin
 *   on_market   PUB_MKT：公共状态更新之后
 *   on_signal   PUB_SIG：公共状态更新之后
 *   on_result   ORD_STS 成交 / 终态回报
 *   after_update / on_status_changed  需要跟随公共状态的模式（FAST 的线程快照）
 *
 * 新增模式：在 modes/ 下加一个子类（声明放 modes/pricer_modes.h），在 pricer_mode_t::create 里登记。
 *
 * 线程：所有钩子都在 regression_t 的策略锁内调用（FAST 后台线程除外，见 fast_mode_t）。
 * 子类通过本类的同名引用成员（stat_、param_、order_handler_ 等）读写 regression_t 的状态，
 * 所以从 regression_t 搬过来的逻辑代码不用改写。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_PRICER_MODE_T__
#define __PLOUTUS_PRICER_STRATEGY_PRICER_MODE_T__

#include "regression_stat_t.h"
#include "types/market_data_t.h"
#include "ploutus/time/trading_hours_t.h"
#include "ploutus/interface/receptor_i.h"

#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class regression_t;
            class order_handler_t;
            class losswin_handler_t;

            class pricer_mode_t
            {
                public:
                    /* 按 pricer_type 建对应模式；pricer_type 与模式类的对应关系只在这里。 */
                    static std::unique_ptr<pricer_mode_t> create(regression_stat_t::pricer_type_t type, regression_t& strategy);

                    explicit pricer_mode_t(regression_t& strategy);
                    virtual ~pricer_mode_t() = default;
                    pricer_mode_t(const pricer_mode_t&) = delete;
                    pricer_mode_t& operator=(const pricer_mode_t&) = delete;

                    /* 读 strategy_info.conf 里本模式的参数，并设 stat_.use_signal / use_bigsig / use_losswin。 */
                    virtual void init(const std::string& strategy_name) = 0;
                    /* PUB_MKT：行情、时段、涨跌停状态已更新。 */
                    virtual void on_market() = 0;
                    /* PUB_SIG：因子与 bigsig 已更新。 */
                    virtual void on_signal() {}
                    /* ORD_STS：成交 / 终态回报。默认只刷新交易状态。 */
                    virtual void on_result(int64_t filled_volume, double filled_px);
                    /* PUB_MKT / PUB_SIG 的公共状态更新完、调 on_market / on_signal 之前。 */
                    virtual void after_update() {}
                    /* trading_status 刚变为 status（可能来自控制线程）。 */
                    virtual void on_status_changed(regression_stat_t::trading_status_t status) { (void)status; }
                    /* stop() 时是否撤单并平掉全部持仓；bracket 类模式由 losswin 自行收尾，返回 false。 */
                    virtual bool close_on_stop() const { return true; }
                    /* 正 / 负信号加权合（只有基于 top 信号的模式有）。 */
                    virtual double pos_signal() const { return NAN; }
                    virtual double neg_signal() const { return NAN; }
                    /* 打印本模式参数。 */
                    virtual void show_param() {}
                    /* 策略关停：停掉本模式自己的后台任务并等它结束。不在策略锁内调用。 */
                    virtual void shutdown() {}

                protected:
                    // ---- 转发到 regression_t 的公共操作 ----
                    void update_trading_status();
                    void close_all_position();
                    void stop();
                    bool is_ready();
                    void update_bigsig(bigsig_param_t& bigsig_param, const signal_stat_t& signal);
                    /* 退订时交给 Ss 的接收者，与订阅时相同（见 regression_t::feed_receptor）。 */
                    std::shared_ptr<ploutus::i::receptor_i> feed_receptor();
                    void unsubscribe_all(std::shared_ptr<ploutus::i::receptor_i> receptor);
                    void unsubscribe_signal(std::shared_ptr<ploutus::i::receptor_i> receptor);
                    void print_signal_param(const signal_param_t& param);
                    void print_bigsig_param(const bigsig_param_t& param);

                    regression_t& strategy_;

                    // ---- regression_t 状态的别名：名字与 regression_t 成员一致 ----
                    param_t& param_;
                    const std::string& tag_;
                    const symbol_info_t& symbol_;
                    regression_stat_t& stat_;
                    std::recursive_mutex& strategy_mutex_;
                    std::mutex& snapshot_mutex_;
                    std::shared_ptr<order_handler_t>& order_handler_;
                    std::shared_ptr<losswin_handler_t>& losswin_handler_;
                    uint64_t& exch_time_;
                    std::vector<bar_t>& bar_data_;
                    ploutus::types::market_data_t*& market_data_;
                    std::vector<double>& sample_signals_;
                    std::vector<uint64_t>& losswin_order_id_;
                    ploutus::time::trading_hours_t& trading_hours_;
            };
        }
    }
}

#endif
