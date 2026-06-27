/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t — 策略主类：订阅行情/因子、按 exec_mode 决策、驱动 order_handler 发单。
 *
 * 在整条 Pricer 链路中的位置：
 *   subscriber_t → Ss SUB_SYM/SUB_SIG → recv(PUB_MKT/PUB_SIG)
 *   → take_md_logic / top_md_logic / …（见 exec_mode）
 *   → order_handler_t::smart_* / gfd_limit_order
 *   → recv(ORD_STS) 经 order_handler 责任链回到本类 *\_result_logic
 *
 * 工厂：new_strategy(strategy_name, tradingday, trade_server, signal_server)
 * 配置：strategy_info.conf（exec_mode、signal、bigsig、risk 等）
 * 详见 docs/SIGNAL_TO_ORDER.md、docs/E2E_PIPELINE.md。
 */

#ifndef __PLOUTUS_PRICER_STRATEGY_REGRESSION_T__
#define __PLOUTUS_PRICER_STRATEGY_REGRESSION_T__

#include "subscriber_t.h"
#include "order_handler_t.h"
#include "losswin_handler_t.h"
#include "regression_stat_t.h"
#include "position_monitor_t.h"
#include "protobuf/signal_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/time/trading_hours_t.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/signal/market_data_t.h"

#include <map>
#include <mutex>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /**
            * 单策略实例：继承 subscriber_t 管理 Ss 订阅，实现 receptor_i 收 PUB_MKT/PUB_SIG/ORD_STS。
            *
            * 生命周期：
            *   1. new_strategy → init → setup_order_chain（order_handler ± losswin_handler）
            *   2. start → subscribe_symbol/signal → 每 tick take_md_logic 等
            *   3. stop/kill → close_all_position → unsubscribe
            *
            * exec_mode 分支（strategy_info.conf）：TAKE、FAST、PATS、SWING、BAR_INTERVAL、
            *   VOLUME_REVERSE、VOLUME_BAR、TOP、DAILY、BARTOP、INTRADAY_VOLUME 等。
            */
            class regression_t : public ploutus::i::receptor_i, public subscriber_t, public std::enable_shared_from_this<regression_t>
            {
                private:
                    /** 私有构造；由 new_strategy 工厂调用。 */
                    regression_t(const std::string& strategy_name, std::shared_ptr<i::sender_i> trade_server, std::shared_ptr<i::sender_i> signal_server);

                public:
                    /**
                     * 工厂：读 strategy_info.conf，init → setup_order_chain，返回 shared_ptr。
                     * @param tradingday 回测/实盘交易日，传入 init 做 bar/日频参数对齐
                    */
                    static std::shared_ptr<regression_t> new_strategy(const std::string& strategy_name, const std::string& tradingday, std::shared_ptr<ploutus::i::sender_i> trade_server, std::shared_ptr<ploutus::i::sender_i> signal_server);

                    ~regression_t(void);
                    regression_t(const regression_t&) = delete;
                    regression_t& operator = (const regression_t&) = delete;

                    /**
                     * 消息入口：PUB_MKT → exec_mode 对应 *_md_logic；PUB_SIG → 更新 signals_；
                     * ORD_STS → order_handler 链回到 *_result_logic。
                    */
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

                    /** 打印策略状态摘要（持仓、信号、exec_mode 等）。 */
                    void show_status();
                    /** 打印当前持仓与 PnL（委托 order_handler position_monitor）。 */
                    void show_position();
                    /** 打印 realized/unrealized PnL。 */
                    void show_pnl();
                    /** 按 exec_mode 打印对应 param 段（take/top/daily 等）。 */
                    void show_param();
                    /** 打印 risk_ 限额与当前敞口。 */
                    void show_risk();
                    /** 强制平仓并 stop；不可恢复运行。 */
                    void kill();
                    /** 运行时调整 risk_.max_loss（止损阈值）。 */
                    void set_max_loss(double max_loss);
                    /** 运行时调整单笔/目标交易量。 */
                    void set_trade_size(int trade_size);
                    /** subscribe_symbol/signal，置 stat_.status 为运行态。 */
                    void start();
                    /** close_all_position → unsubscribe → 停止收单逻辑。 */
                    void stop();
                    /** 暂停发单逻辑，仍收行情/因子。 */
                    void freeze();
                    /** 解除 freeze，恢复 trading_logic。 */
                    void unfreeze();
                    /** 当前策略 PnL（position_monitor total）。 */
                    double get_pnl();
                    /** 末次 PUB_MKT 的 exchange 时间戳（纳秒）。 */
                    uint64_t get_lastupdate();
                    /** symbol_.contract，即 trade_symbol 解析后的合约名。 */
                    std::string get_trade_contract();
                    /** stat_.status 是否为 STOP/KILL。 */
                    bool is_stop();
                    /** 累计滑点均值（position_monitor avg_slippage）。 */
                    double get_slippage();
                    /** 已处理 tick 计数（stat_.count）。 */
                    uint64_t get_count();
                    /** 正信号加权合（TOP/TAKE 等模式用）。 */
                    double get_pos_signal();
                    /** 负信号加权合。 */
                    double get_neg_signal();

                private:
                    //INITIALIZATION
                    /** 读 strategy_info.conf：symbol、risk、exec_mode 与各 init_*_param。 */
                    void init(const std::string& strategy, const std::string& tradingday);
                    /** 构造 order_handler_，按 use_losswin 决定是否插入 losswin_handler 责任链。 */
                    void setup_order_chain();
                    /** 从 strategy_parser 填充 symbol_（contract、ticksize、multiplier）。 */
                    void init_trade_symbol(const std::string& strategy, symbol_info_t& symbol);
                    /** 初始化 risk_：max_size、max_loss、per-contract 限额。 */
                    void init_risk(const std::string& strategy, risk_param_t& param, const symbol_info_t& symbol, const uint64_t size);

                    /** 解析 signals.conf 系数，subscribe_signal，填充 signals_ / sig2coeff_。 */
                    void init_signal(const std::string& strategy);
                    void init_top_param(const std::string& strategy, top_param_t& param);
                    void init_take_param(const std::string& strategy, take_param_t& param);
                    void init_daily_param(const std::string& strategy, daily_param_t& param);
                    void init_swing_param(const std::string& strategy, swing_param_t& param);
                    void init_bartop_param(const std::string& strategy, bartop_param_t& param);
                    void init_signal_param(const std::string& strategy, signal_param_t& param);
                    void init_bigsig_param(const std::string& strategy, bigsig_param_t& param);
                    void init_bar_interval_param(const std::string& strategy, bar_interval_param_t& param);
                    void init_volume_reverse_param(const std::string& strategy, volume_reverse_param_t& param);

                    /** 更新 stat_.status；返回是否允许继续交易。 */
                    bool update_status(int status);
                    /** 消费 PUB_SIG 更新 sample_signals_；@return 最新 exchange 时间。 */
                    uint64_t update_signal(signal_param_t& signal_param, bool& updated);
                    /** 根据 signal 统计更新 bigsig 阈值/状态。 */
                    void update_mkt_status();
                    void update_time_status();
                    void update_trading_status();
                    void update_bigsig(bigsig_param_t& bigsig_param, const signal_stat_t& signal);
                    //TAKE regression_t_take_logic
                    /** TAKE 模式：每 tick 行情决策入口（same_tick / prepare_take_order）。 */
                    void take_md_logic();
                    void same_tick_md_logic();
                    void take_trading_logic();
                    void same_tick_signal_logic();

                    /** 计算目标成交量 tgt_vol 与需撤量 cancel_vol，供 smart_* 发单。 */
                    void prepare_take_order(int64_t& tgt_vol, int64_t& cancel_vol);
                    /** ORD_STS 终态回调：更新 stat_ 与持仓逻辑。 */
                    void take_result_logic(int64_t volume, double price);

                    //FAST regression_t_fast_logic
                    void fast_md_logic();

                    /** FAST 静态交易逻辑：可在独立线程调用 strategy 发单。 */
                    void fast_signal_logic();
                    void fast_result_logic(int64_t volume, double price);
                    static void fast_trading_logic(std::string LOG, regression_stat_t stat, symbol_info_t symbol, take_param_t param, signal_stat_t* signal, bigsig_stat_t* bigsig, ploutus::signal::market_data_t* md, std::shared_ptr<regression_t> strategy);

                    //PATS regression_t_pats_logic
                    void pats_md_logic();
                    void pats_trading_logic();
                    void pats_result_logic(int64_t volume, double price);
                    //SWING regression_t_swing_logic
                    void swing_md_logic();
                    void swing_trading_logic();
                    void swing_result_logic(int64_t volume, double price);

                    //BAR_INTERVAL regression_t_bar_interval_logic
                    void bar_interval_md_logic();

                    /** 到达 bar 边界时 checkpoint（换 bar、记 PnL）。 */
                    void bar_interval_log_pnl();
                    void bar_interval_checkpoint_logic();
                    void bar_interval_result_logic(int64_t volume, double price);

                    //VOLUME_REVERSE regression_t_volume_reverse
                    void volume_reverse_log_pnl();
                    void volume_reverse_md_logic();
                    void volume_reverse_checkpoint_logic();
                    void volume_reverse_result_logic(int64_t volume, double price);

                    //VOLUME_BAR
                    void volume_bar_log_pnl();
                    void volume_bar_md_logic();
                    void volume_bar_checkpoint_logic();
                    void volume_bar_result_logic(int64_t volume, double price);
                    void init_volume_bar_param(const std::string& strategy, volume_bar_param_t& param);

                    //TOP regression_t_top_logic
                    void top_md_logic();
                    void top_std_logic();
                    void top_sum_logic();
                    void top_open_logic();
                    void top_result_logic(int64_t volume, double price);

                    //DAILY regression_t_daily_plain_logic
                    void daily_plain_md_logic();
                    void daily_plain_calc_score();
                    void daily_plain_trading_logic();
                    void daily_plain_result_logic(int64_t volume, double price);

                    //BARTOP
                    void bartop_md_logic();
                    void bartop_check_limit();
                    void bartop_trading_logic();
                    void bartop_result_logic(int64_t volume, double price);

                    //INTRADAY_VOLUME
                    void intraday_volume_md_logic();
                    void intraday_volume_result_logic(int64_t volume, double price);
                    void init_intraday_volume_param(const std::string& strategy, intraday_volume_param_t& param);

                    //pirnt info
                    void show_symbol();
                    void print_param(const top_param_t& param);
                    void print_param(const take_param_t& param);
                    void print_param(const daily_param_t& param);
                    void print_param(const swing_param_t& param);
                    void print_param(const volume_bar_param_t& param);
                    void print_param(const bar_interval_param_t& param);
                    void print_bigsig_param(const bigsig_param_t& param);
                    void print_signal_param(const signal_param_t& param);
                    void print_param(const volume_reverse_param_t& param);
                    void print_param(const intraday_volume_param_t& param);
                    void print_param(const bartop_param_t& param, uint64_t barsize);

                    /** stop/kill 路径：撤单并 flatten 至 0 持仓。 */
                    void close_all_position();
                    /** 行情/因子/交易时段均就绪且未 stop。 */
                    bool is_ready();
                    void print_md();
                    void print_signal(const signal_param_t& param);
                    void print_bigsig(const bigsig_stat_t& bigsig);

                private:
                    std::shared_ptr<order_handler_t> order_handler_;       // 发单/撤单与 ORD_STS 首段处理
                    std::shared_ptr<losswin_handler_t> losswin_handler_;   // use_losswin 时插入责任链；否则为空
                    std::string LOG_;                                      // 日志前缀 "[regression <strategy>]"
                    param_t param_;                                        // exec_mode 对应参数联合体（take/top/daily 等）
                    risk_param_t risk_;                                    // max_size/max_loss 等运行时风控限额
                    symbol_info_t symbol_;                                 // trade_symbol 解析：contract/ticksize/multiplier
                    std::recursive_mutex m_;
                    regression_stat_t stat_;                               // 运行态：status/count/信号就绪/bigsig 阈值

                    ploutus::time::trading_hours_t trading_hours_;         // 交易时段判定；freeze/stop 与 bar 边界
                    std::vector<ploutus::signal::signal_t*> signals_;      // SUB_SIG 绑定的因子指针；PUB_SIG 更新 value
                    std::map<std::string, double> sig2coeff_;              // 因子名 → regression 加权系数（signals.conf）
                    std::vector<double> sample_signals_;                     // 与 signals_ 对齐的最近样本值缓存
                    std::vector<uint64_t> losswin_order_id_;               // losswin bracket 主单 local_id；log_summary 用
                    ploutus::signal::market_data_t* md_;                   // ACK_MKT 绑定；各 *_md_logic 读盘口
                    std::vector<bar_t> bar_data_;                          // BAR_INTERVAL/VOLUME_BAR 等模式的 K 线缓冲
                    uint64_t exch_time_;                                   // 末次 PUB_MKT 的 exchange 时间戳（纳秒）
            };
        }
    }
}

#endif
