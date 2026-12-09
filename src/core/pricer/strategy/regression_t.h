/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t — Pricer 策略主类（单策略实例）。
 * 职责：
 * - subscriber_t：SUB_SYM/SUB_SIG 订阅行情与因子；recv 消费 PUB_MKT/PUB_SIG/ORD_STS
 * - 按 stat_.pricer_type（exec_mode）路由至 *_md_logic / *_result_logic
 * - order_handler_t（± losswin_handler 责任链）：smart_* / gfd_limit 发单与持仓监控
 * - 风控：max_loss / unrealized_max_loss 触发 STOPPED / PSEUDO_TRADING；close_all_position 强平
 * 线程契约：非线程安全；recv 由 Ss/Td 回调线程串行驱动；m_ 保护 take/close 等发单路径防同线程重入。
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
#include "types/market_data_t.h"
#include "protobuf/signal_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/time/trading_hours_t.h"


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

                    /** 打印 realized/unrealized PnL（use_losswin 时汇总 bracket 单）。 */
                    void show_pnl();
                    /** 按 exec_mode 打印对应 param 段（take/top/daily 等）。 */
                    void show_param();
                    /** 打印策略状态摘要（持仓、信号、exec_mode 等）。 */
                    void show_status();
                    /** 打印当前持仓与 PnL（委托 order_handler position_monitor）。 */
                    void show_position();
                    /** 打印 risk_ 限额与当前敞口。 */
                    void show_risk();
                    /** 强制平仓并 stop；不可恢复运行。 */
                    void kill();
                    /** 运行时调整 risk_.max_loss（止损阈值）。 */
                    void set_max_loss(double max_loss);
                    /** 运行时调整单笔/目标交易量 stat_.size。 */
                    void set_trade_size(int trade_size);
                    /** subscribe_symbol/signal，置 stat_.status 为运行态。 */
                    void start();
                    /** close_all_position → unsubscribe → 停止收单逻辑。 */
                    void stop();
                    /** 暂停发单逻辑，仍收行情/因子（进入 PSEUDO_TRADING）。 */
                    void freeze();
                    /** 解除 freeze，恢复 TRADING。 */
                    void unfreeze();
                    /** 当前策略 PnL（position_monitor total）。 */
                    double get_pnl();
                    /** 末次 PUB_MKT 的 exchange 时间戳（纳秒）。 */
                    uint64_t get_lastupdate();
                    /** symbol_.contract，即 trade_symbol 解析后的合约名。 */
                    std::string get_trade_contract();
                    /** stat_.trading_status 是否为 STOPPED。 */
                    bool is_stop();
                    /** 累计滑点均值（position_monitor avg_slippage）。 */
                    double get_slippage();
                    /** 已处理 tick 计数（stat_.count）。 */
                    uint64_t get_count();
                    /** 正信号加权合（TOP/VOLUME_BAR/VOLUME_REVERSE 等模式用）。 */
                    double get_pos_signal();
                    /** 负信号加权合。 */
                    double get_neg_signal();

                private:
                    /** 读 strategy_info.conf：symbol、risk、exec_mode 与各 init_*_param。 */
                    void init(const std::string& strategy, const std::string& tradingday);
                    /** 构造 order_handler_，按 use_losswin 决定是否插入 losswin_handler 责任链。 */
                    void setup_order_chain();
                    /** 从 strategy_parser 填充 symbol_（contract、ticksize、multiplier）并 SUB_SYM。 */
                    void init_trade_symbol(const std::string& strategy, symbol_info_t& symbol);
                    /** 初始化 risk_：max_size、max_loss、per-contract 限额（tick × multiplier × size）。 */
                    void init_risk(const std::string& strategy, risk_param_t& param, const symbol_info_t& symbol, const uint64_t size);

                    /** 解析 signals.conf 系数，subscribe_signal，填充 signals_ / sig2coeff_。 */
                    void init_signal(const std::string& strategy);
                    /** TOP 模式：sample 窗口、flat_time、trade_logic、check_points_flatten 等。 */
                    void init_top_param(const std::string& strategy, top_param_t& param);
                    /** TAKE/FAST 模式：take、low_take、late_exec。 */
                    void init_take_param(const std::string& strategy, take_param_t& param);
                    /** DAILY 模式：ma5、volume、capital、fund_bias、exec_time 等。 */
                    void init_daily_param(const std::string& strategy, daily_param_t& param);
                    /** SWING 模式：take、stop_loss、take_profit。 */
                    void init_swing_param(const std::string& strategy, swing_param_t& param);
                    /** BARTOP 模式：take、hl_ratio、stop_loss、take_profit、top_size。 */
                    void init_bartop_param(const std::string& strategy, bartop_param_t& param);
                    /** 信号模型：is_delta_model、use_exch_time 等。 */
                    void init_signal_param(const std::string& strategy, signal_param_t& param);
                    /** 大单信号阈值：fixed / max_open 样本估计。 */
                    void init_bigsig_param(const std::string& strategy, bigsig_param_t& param);
                    /** BAR_INTERVAL 模式：checkpoints、standardized、adjust 等。 */
                    void init_bar_interval_param(const std::string& strategy, bar_interval_param_t& param);
                    /** VOLUME_REVERSE 模式：base_volume_time、checkpoints、volume_thresh 等。 */
                    void init_volume_reverse_param(const std::string& strategy, volume_reverse_param_t& param);

                    /** 更新 stat_.trading_status 状态机；返回是否允许切换。 */
                    bool update_status(int status);
                    /** 消费 PUB_SIG 更新 sample_signals_；@return 最新 exchange 时间。 */
                    uint64_t update_signal(signal_param_t& signal_param, bool& updated);
                    /** 根据 mid 与涨跌停更新 stat_.mkt_status（NORMAL/SOFT_ALERT/HARD_ALERT/HIT_LIMIT）。 */
                    void update_mkt_status();
                    /** 根据 trading_hours_ 更新 stat_.time_status；PSEUDO_TRADING 到期恢复 TRADING。 */
                    void update_time_status();
                    /** 行情/信号就绪推进 INIT→READY→TRADING；TRADING 中检查 max_loss 并触发 STOP/PSEUDO。 */
                    void update_trading_status();
                    /** 根据 signal 统计更新 bigsig 阈值/状态。 */
                    void update_bigsig(bigsig_param_t& bigsig_param, const signal_stat_t& signal);

                    /** TAKE 模式：每 tick 行情决策入口（NEXT_TICK_MR / NEXT_TICK_MR_BIG_SIG）。 */
                    void take_md_logic();
                    /** SAME_TICK_TAKER：同一 PUB_MKT tick 内信号更新即触发。 */
                    void same_tick_md_logic();
                    /** 根据 prepare_take_order 输出执行撤单与 smart_* 发单。 */
                    void take_trading_logic();
                    /** SAME_TICK_TAKER：PUB_SIG 先于 PUB_MKT 时的信号触发路径。 */
                    void same_tick_signal_logic();
                    /** 计算目标成交量 tgt_vol 与需撤量 cancel_vol，供 smart_* 发单。 */
                    void prepare_take_order(int64_t& tgt_vol, int64_t& cancel_vol);
                    /** ORD_STS 终态回调：刷新 trading_status。 */
                    void take_result_logic(int64_t volume, double price);

                    /** FAST 模式：PUB_MKT 入口，detach 异步 fast_trading_logic 线程。 */
                    void fast_md_logic();
                    /** FAST 模式：PUB_SIG 入口，同步触发 fast_signal_logic。 */
                    void fast_signal_logic();
                    /** FAST 模式 ORD_STS 终态回调。 */
                    void fast_result_logic(int64_t volume, double price);
                    /** FAST 静态交易逻辑：late_exec sleep 后 IOC/市价发单；可在独立线程调用。 */
                    static void fast_trading_logic(std::string LOG, regression_stat_t stat, symbol_info_t symbol, take_param_t param, 
                        signal_stat_t* signal, bigsig_stat_t* bigsig, ploutus::types::market_data_t* md, std::shared_ptr<regression_t> strategy);

                    /** PATS 模式：GFD 双边挂单 + 动态撤单维护报价带。 */
                    void pats_md_logic();
                    void pats_trading_logic();
                    void pats_result_logic(int64_t volume, double price);

                    /** SWING 模式：波段持仓 + trailing 止损 + bigsig 入场。 */
                    void swing_md_logic();
                    void swing_trading_logic();
                    void swing_result_logic(int64_t volume, double price);

                    /** BAR_INTERVAL 模式：定时 checkpoint 上 top 信号 + 价格相对 market_px 决策。 */
                    void bar_interval_md_logic();

                    /** 到达 bar 边界时记录 PnL 日志。 */
                    void bar_interval_log_pnl();
                    void bar_interval_checkpoint_logic();
                    void bar_interval_result_logic(int64_t volume, double price);

                    /** VOLUME_REVERSE 模式：checkpoint 上量突变 + mean/px/std 信号开平。 */
                    void volume_reverse_log_pnl();
                    void volume_reverse_md_logic();
                    void volume_reverse_checkpoint_logic();
                    void volume_reverse_result_logic(int64_t volume, double price);

                    /** VOLUME_BAR 模式：成交量达阈值触发 checkpoint 交易。 */
                    void volume_bar_log_pnl();
                    void volume_bar_md_logic();
                    void volume_bar_checkpoint_logic();
                    void volume_bar_result_logic(int64_t volume, double price);
                    /** VOLUME_BAR 参数：mean_take/px_take、volume_thresh、max_trades 等。 */
                    void init_volume_bar_param(const std::string& strategy, volume_bar_param_t& param);

                    /** TOP 模式：采样窗口内累积信号，sample_etime 后一次性开仓。 */
                    void top_md_logic();
                    void top_std_logic();
                    void top_sum_logic();
                    void top_open_logic();
                    void top_result_logic(int64_t volume, double price);

                    /** DAILY 模式：日频 score 驱动调仓（DAILY_PLAIN）。 */
                    void daily_plain_md_logic();
                    void daily_plain_calc_score();
                    void daily_plain_trading_logic();
                    void daily_plain_result_logic(int64_t volume, double price);

                    /** BARTOP 模式：时间 bar 收束后 top 信号 + hl_ratio 开仓。 */
                    void bartop_md_logic();

                    /** bar 内 tick 间检查 take_profit/stop_loss。 */
                    void bartop_check_limit();
                    void bartop_trading_logic();
                    void bartop_result_logic(int64_t volume, double price);

                    /** INTRADAY_VOLUME 模式：多 stage checkpoint 量价+持仓量触发 bracket。 */
                    void intraday_volume_md_logic();
                    void intraday_volume_result_logic(int64_t volume, double price);

                    /** INTRADAY_VOLUME 参数：volume_thresholds、checkpoints、stops_sizes 等。 */
                    void init_intraday_volume_param(const std::string& strategy, intraday_volume_param_t& param);

                    /** 打印 symbol_ 合约元数据。 */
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

                    /** 调试：打印末 tick 盘口快照。 */
                    void print_md();
                    void print_signal(const signal_param_t& param);
                    void print_bigsig(const bigsig_stat_t& bigsig);

                private:
                    // ---- recv 子处理器 ----
                    void on_ack_sig(const ploutus::protobuf::msg_t& msg);
                    void on_ack_mkt(const ploutus::protobuf::msg_t& msg);
                    void on_pub_mkt(const ploutus::protobuf::msg_t& msg);
                    void on_pub_sig(const ploutus::protobuf::msg_t& msg);
                    void on_ord_sts(const ploutus::protobuf::msg_t& msg);
                
                    // ---- 内层路由 ----
                    void dispatch_md_logic();                                            // PUB_MKT → *_md_logic
                    void dispatch_result_logic(int64_t filled_volume, double filled_px); // ORD_STS → *_result_logic

                    // ---- 转发 ----
                    void forward_to_order_chain(const ploutus::protobuf::msg_t& msg);

                private:
                    param_t param_;                                        // exec_mode 对应参数联合体（take/top/daily 等）
                    std::string LOG_;                                      // 日志前缀 "[regression <strategy>]"
                    risk_param_t risk_;                                    // max_size/max_loss 等运行时风控限额
                    symbol_info_t symbol_;                                 // trade_symbol 解析：contract/ticksize/multiplier
                    regression_stat_t stat_;                               // 运行态：status/count/信号就绪/bigsig 阈值
                    std::recursive_mutex mutex_;                           // 保护 close/take 等发单路径；同线程重入
                    std::shared_ptr<order_handler_t> order_handler_;       // 发单/撤单与 ORD_STS 首段处理
                    std::shared_ptr<losswin_handler_t> losswin_handler_;   // use_losswin 时插入责任链；否则为空

                    uint64_t exch_time_;                                   // 末次 PUB_MKT 的 exchange 时间戳（纳秒）
                    std::vector<bar_t> bar_data_;                          // BAR_INTERVAL/VOLUME_BAR 等模式的 K 线缓冲
                    ploutus::types::market_data_t* md_;                    // ACK_MKT 绑定；各 *_md_logic 读盘口
                    std::vector<double> sample_signals_;                   // 与 signals_ 对齐的最近样本值缓存
                    std::vector<uint64_t> losswin_order_id_;               // losswin bracket 主单 local_id；log_summary 用
                    std::map<std::string, double> sig2coeff_;              // 因子名 → regression 加权系数（signals.conf）
                    ploutus::time::trading_hours_t trading_hours_;         // 交易时段判定；freeze/stop 与 bar 边界
                    std::vector<ploutus::signal::signal_t*> signals_;      // SUB_SIG 绑定的因子指针；PUB_SIG 更新 value
            };
        }
    }
}

#endif
