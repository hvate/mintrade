/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t — Pricer 策略主类（单策略实例）。
 * 职责：
 * - subscriber_t：SUB_SYM/SUB_SIG 订阅行情与因子；recv 消费 PUB_MKT/PUB_SIG/ORD_STS
 * - 按 pricer_type 建 pricer_mode_t 子类（modes/），PUB_MKT / PUB_SIG / ORD_STS 处理完公共状态后交给它
 * - order_handler_t（± losswin_handler 责任链）：smart_* / gfd_limit 发单与持仓监控
 * - 风控：max_loss / unrealized_max_loss 触发 STOPPED / PSEUDO_TRADING；close_all_position 强平
 * 线程契约（两种运行方式，new_strategy 的 engine_config.threaded 选）：
 *   - 策略引擎（实盘）：策略有自己的事件线程（strategy_engine_t）。Ss 和 Ts 只把行情 / 因子 / 回报投进队列就返回，
 *     事件线程按到达顺序逐条处理；PUB_MKT / PUB_SIG 处理的是入队时拍下的行情和因子值。
 *   - 调用方线程（回测、单测、Python）：recv 在 Ss 行情线程（PUB_MKT / PUB_SIG）、Ts 工作线程（经订单责任链送 ORD_STS）上直接执行。
 *   两种方式下，事件处理与全部公开接口（控制线程调 start/stop/freeze 等）都先拿 strategy_mutex_，策略逻辑串行执行。
 *   FAST 模式的后台下单线程不拿该锁，只读原子标记与快照（见 modes/pricer_modes.h fast_mode_t）。
 * 关停：lifecycle_i::shutdown 由 runtime::engine_t 调用，见下方 shutdown()。
 * 工厂：new_strategy(strategy_name, tradingday, trade_server, signal_server, engine_config)
 * 配置：strategy_info.conf（exec_mode、signal、bigsig、risk 等）
 * 详见 docs/SIGNAL_TO_ORDER.md、docs/E2E_PIPELINE.md。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_REGRESSION_T__
#define __PLOUTUS_PRICER_STRATEGY_REGRESSION_T__

#include "subscriber_t.h"
#include "pricer_mode_t.h"
#include "order_handler_t.h"
#include "losswin_handler_t.h"
#include "regression_stat_t.h"
#include "strategy_engine_t.h"
#include "position_monitor_t.h"
#include "md_delay_monitor_t.h"
#include "types/market_data_t.h"
#include "protobuf/signal_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/time/trading_hours_t.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/interface/lifecycle_i.h"

#include <map>
#include <mutex>
#include <memory>
#include <vector>
#include <string>
#include <algorithm>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class regression_t : public ploutus::i::receptor_i, public subscriber_t, public ploutus::i::lifecycle_i,
                public strategy_event_sink_i, public std::enable_shared_from_this<regression_t>
            {
                    // 各模式经 pricer_mode_t 的引用成员与转发函数读写本类状态
                    friend class pricer_mode_t;

                private:
                    /* 私有构造；由 new_strategy 工厂调用。 */
                    regression_t(const std::string& strategy_name, std::shared_ptr<i::sender_i> trade_server, std::shared_ptr<i::sender_i> signal_server);

                public:
                    /*
                     * 工厂：读 strategy_info.conf，init → setup_order_chain → 向 Ts 认领旧单，返回 shared_ptr。
                     * @param tradingday 回测/实盘交易日，传入 init 做 bar/日频参数对齐
                     * @param engine_config threaded 为 true 时建策略引擎：订阅和认领在起线程前完成，期间到达的消息先排队，
                     *   返回前起事件线程；为 false（默认）时消息在调用方线程直接处理
                     */
                    static std::shared_ptr<regression_t> new_strategy(const std::string& strategy_name, const std::string& tradingday,
                        std::shared_ptr<ploutus::i::sender_i> trade_server, std::shared_ptr<ploutus::i::sender_i> signal_server,
                        const strategy_engine_config_t& engine_config = strategy_engine_config_t());

                    ~regression_t(void);
                    regression_t(const regression_t&) = delete;
                    regression_t& operator = (const regression_t&) = delete;

                    /*
                     * 消息入口：PUB_MKT → mode_->on_market；PUB_SIG → 更新 signals_ 后 mode_->on_signal；
                     * ORD_STS → order_handler 链回到 mode_->on_result。
                     */
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

                    // ---- strategy_event_sink_i：策略引擎在事件线程上回调，都先拿策略锁 ----
                    /* Ss 侧消息；PUB_MKT / PUB_SIG 用 frame 里入队时的行情和因子值。 */
                    void on_feed_event(const ploutus::protobuf::msg_t& msg, const strategy_feed_frame_t& frame) override;
                    /* Ts 回报（ORD_STS / TD_SESSION）：从订单责任链头 order_handler_ 进入。 */
                    void on_report_event(const ploutus::protobuf::msg_t& msg) override;
                    /* 投到策略线程的任务（Ts 认领旧单的回调）。 */
                    void on_job_event(const std::function<void()>& job) override;

                    /* 策略引擎；调用方线程模式下为空。 */
                    std::shared_ptr<strategy_engine_t> engine() const { return engine_; }
                    /* 订阅 / 退订行情和因子时交给 Ss 的接收者：有引擎时是引擎的行情口，否则是自己。 */
                    std::shared_ptr<ploutus::i::receptor_i> feed_receptor();

                    /* 打印已实现 / 未实现盈亏（use_losswin 时汇总 bracket 单）。 */
                    void show_pnl();
                    /* 打印本模式的参数段（mode_->show_param）。 */
                    void show_param();
                    /* 打印策略状态摘要（持仓、信号、exec_mode 等）。 */
                    void show_status();
                    /* 打印当前持仓与盈亏（取自 order_handler 的 position_monitor）。 */
                    void show_position();
                    /* 打印 risk_ 限额与当前敞口。 */
                    void show_risk();
                    /* 强制平仓并 stop；不可恢复运行。 */
                    void kill();
                    /* 运行时调整 risk_.max_loss（止损阈值）。 */
                    void set_max_loss(double max_loss);
                    /* 运行时调整单笔/目标交易量 stat_.size。 */
                    void set_trade_size(int trade_size);
                    /* subscribe_symbol/signal，置 stat_.status 为运行态。 */
                    void start();
                    /* close_all_position → unsubscribe → 停止收单逻辑。 */
                    void stop();
                    /*
                     * 关停：先停策略引擎的事件线程（排队中的事件不再处理），之后不再处理任何消息、不再发单和撤单，
                     * FAST 模式还没到期的延迟单作废、正在执行的等它结束。
                     * 不撤单、不平仓（那是 stop / kill 的事，需要的话在 shutdown 之前调）。幂等。
                     */
                    void shutdown() override;
                    /* 暂停发单逻辑，仍收行情/因子（进入 PSEUDO_TRADING）。 */
                    void freeze();
                    /* 解除 freeze，恢复 TRADING。 */
                    void unfreeze();
                    /* 当前策略的总盈亏（取自 position_monitor）。 */
                    double get_pnl();
                    /* 末次 PUB_MKT 的 exchange 时间戳（纳秒）。 */
                    uint64_t get_lastupdate();
                    /* symbol_.contract，即 trade_symbol 解析后的合约名。 */
                    std::string get_trade_contract();
                    /* stat_.trading_status 是否为 STOPPED。 */
                    bool is_stop();

                    /* 实际持仓为 0 且没有挂单、未确认单。进程退出前确认收盘平仓已走完。 */
                    bool is_flat();

                    /* 实际持仓（手）和是否还有挂单，退出时打日志用。 */
                    int64_t get_position();
                    bool has_working_orders();
                    /* 累计滑点均值（取自 position_monitor 的 avg_slippage）。 */
                    double get_slippage();
                    /* 已处理 tick 计数（stat_.count）。 */
                    uint64_t get_count();
                    /* 正信号加权合（TOP/VOLUME_BAR/VOLUME_REVERSE 等模式用）。 */
                    double get_pos_signal();
                    /* 负信号加权合。 */
                    double get_neg_signal();

                private:
                    /* 读 strategy_info.conf：symbol、risk、exec_mode；按 pricer_type 建 mode_ 并由它读本模式参数。 */
                    void init(const std::string& strategy, const std::string& tradingday);
                    /* 构造 order_handler_，按 use_losswin 决定是否插入 losswin_handler 责任链。 */
                    void setup_order_chain();
                    /* 从 strategy_parser 填充 symbol_（contract、ticksize、multiplier）并 SUB_SYM。 */
                    void init_trade_symbol(const std::string& strategy, symbol_info_t& symbol);
                    /* 初始化 risk_：max_size、max_loss、per-contract 限额（tick × multiplier × size）。 */
                    void init_risk(const std::string& strategy, risk_param_t& param, const symbol_info_t& symbol, const uint64_t size);

                    /* 解析 signals.conf 系数，subscribe_signal，填充 signals_ / sig2coeff_。 */
                    void init_signal(const std::string& strategy);
                    /* 信号模型：is_delta_model、use_exch_time 等。 */
                    void init_signal_param(const std::string& strategy, signal_param_t& param);
                    /* 大单信号阈值：fixed / max_open 样本估计。 */
                    void init_bigsig_param(const std::string& strategy, bigsig_param_t& param);

                    using trading_status_t = regression_stat_t::trading_status_t;

                    /* trading_status 状态机；非法转换打 WARN 并返回 false。 */
                    bool update_status(trading_status_t status);
                    static const char* status_name(trading_status_t status);
                    /* TRADING 中检查 max_loss / unrealized_max_loss。 */
                    void check_loss_limits();
                    /*
                     * 消费 PUB_SIG 更新 sample_signals_；@return 最新 exchange 时间。
                     * @param frame 策略引擎入队时拍下的因子值；为空（调用方线程模式）时现读 Ss 的因子缓冲
                     */
                    uint64_t update_signal(signal_param_t& signal_param, bool& updated, const strategy_feed_frame_t* frame);
                    /* 根据 mid 与涨跌停更新 stat_.mkt_status（NORMAL/SOFT_ALERT/HARD_ALERT/HIT_LIMIT）。 */
                    void update_mkt_status();
                    /* 根据 trading_hours_ 更新 stat_.time_status；PSEUDO_TRADING 到期恢复 TRADING。 */
                    void update_time_status();

                    /*
                     * 行情过期：开了 max_md_delay_ms、处于 TRADING_HOUR、且本地收到时间 − 交易所时间超过阈值。
                     * 过期的 tick 不交给交易模式；强平时段（CLOSE_TIME）不拦，保证收盘前一定能平仓。
                     */
                    bool md_is_stale() const;

                    /* 行情/信号就绪推进 INIT→READY→TRADING；TRADING 中检查 max_loss 并触发 STOP/PSEUDO。 */
                    void update_trading_status();
                    /* 根据 signal 统计更新 bigsig 阈值/状态。 */
                    void update_bigsig(bigsig_param_t& bigsig_param, const signal_stat_t& signal);

                    /* 打印 symbol_ 合约元数据。 */
                    void show_symbol();
                    void print_bigsig_param(const bigsig_param_t& param);
                    void print_signal_param(const signal_param_t& param);

                    /* stop/kill 路径：撤单并 flatten 至 0 持仓。 */
                    void close_all_position();

                    /* 行情/因子/交易时段均就绪且未 stop。 */
                    bool is_ready();

                    /* 调试：打印末 tick 盘口快照。 */
                    void print_md();
                    void print_signal(const signal_param_t& param);
                    void print_bigsig(const bigsig_stat_t& bigsig);

                private:
                    // ---- recv 子处理器 ----
                    /* 持策略锁分发一条消息；frame 为空表示调用方线程模式，PUB 现读 Ss 的共享缓冲。 */
                    void dispatch(const ploutus::protobuf::msg_t& msg, const strategy_feed_frame_t* frame);
                    void on_ack_sig(const ploutus::protobuf::msg_t& msg);
                    void on_ack_mkt(const ploutus::protobuf::msg_t& msg);
                    /* tick 为入队时的快照；为空时从 shared_market_data_ 现拷。 */
                    void on_pub_mkt(const ploutus::types::market_snapshot_t* tick);
                    void on_pub_sig(const strategy_feed_frame_t* frame);
                    void on_ord_sts(const ploutus::protobuf::msg_t& msg);
                    /* 刷新 market_copy_：有快照用快照，没有就从 Ss 共享行情一致地拷一份。 */
                    void refresh_market(const ploutus::types::market_snapshot_t* tick);

                    // ---- 转发 ----
                    void forward_to_order_chain(const ploutus::protobuf::msg_t& msg);

                private:
                    param_t param_;                                        // 各模式共用的 signal / bigsig 参数（模式自己的参数在模式类里）
                    std::string tag_;                                      // 日志前缀 "[regression:<strategy>]"
                    risk_param_t risk_;                                    // max_size/max_loss 等运行时风控限额
                    symbol_info_t symbol_;                                 // trade_symbol 解析：contract/ticksize/multiplier
                    regression_stat_t stat_;                               // 运行态：status/count/信号就绪/bigsig 阈值
                    /*
                     * 策略锁：策略的所有状态只在持有它时读写。事件（策略引擎线程；或调用方线程模式下的 Ss 行情线程、
                     * Ts 工作线程）和外部控制（控制台 / Python 线程）都先拿它，所以策略逻辑在任一时刻只有一个线程在跑。
                     * 有策略引擎时事件只来自一个线程，这把锁只和控制调用争，平时无竞争。
                     * 递归锁：下单后本地撮合可能在同一线程里立即回报，重入 recv。
                     * 加锁顺序：策略锁 → losswin / order_handler 自己的锁；后两者向下游转发时不持锁，Ts 投递回报时也不持锁，
                     * 因此不会反向加锁。持锁期间不得同步等待 Ts / Ss 的工作线程。
                     * FAST 后台线程不拿此锁，只用 fast_mode_t 的 fast_tradable_ / snapshot_mutex_ 下的快照。
                     */
                    std::recursive_mutex strategy_mutex_;
                    std::mutex snapshot_mutex_;                            // 保护 last_signal / bigsig（及 FAST 的盘口快照），FAST 线程据此取快照
                    std::shared_ptr<order_handler_t> order_handler_;       // 发单/撤单与 ORD_STS 首段处理
                    std::shared_ptr<losswin_handler_t> losswin_handler_;   // use_losswin 时插入责任链；否则为空

                    uint64_t exch_time_;                                   // 末次 PUB_MKT 的 exchange 时间戳（纳秒）
                    md_delay_monitor_t md_delay_;                          // 行情延迟统计与过期区间日志（max_md_delay_ns_ > 0 时才记）
                    std::vector<bar_t> bar_data_;                          // BAR_INTERVAL/VOLUME_BAR 等模式的 K 线缓冲
                    uint64_t max_md_delay_ns_ = 0;                         // max_md_delay_ms 换算；0 表示不做行情过期保护
                    // 行情：shared_market_data_ 是 Ss 的共享行情，md 线程逐字段写；策略逻辑只读 market_data_，
                    // 它指向本策略的私有副本 market_copy_，在持策略锁的 PUB_MKT / PUB_SIG 入口一致地刷新
                    // （有策略引擎时用入队时拍下的 tick，否则 market_data_t::copy_from 的 seqlock 读），
                    // 一次处理里看到的买卖价、时间戳属于同一条 tick。
                    // 下游 order_handler / losswin：有策略引擎时也指向 market_copy_（同一线程处理回报）；
                    // 调用方线程模式下拿共享行情，它们在 Ts 回报线程里也会读，自己取快照。
                    ploutus::types::market_data_t* market_data_;                    // ACK_MKT 后指向 market_copy_；各模式读盘口
                    ploutus::types::market_data_t* shared_market_data_ = nullptr;   // ACK_MKT 绑定的 Ss 共享行情
                    ploutus::types::market_data_t market_copy_;                     // 策略私有的一致副本；仅持策略锁时读写
                    std::vector<double> sample_signals_;                   // 与 signals_ 对齐的最近样本值缓存
                    std::vector<uint64_t> losswin_order_id_;               // losswin bracket 主单 local_id；log_summary 用
                    std::map<std::string, double> sig2coeff_;              // 因子名 → regression 加权系数（signals.conf）
                    ploutus::time::trading_hours_t trading_hours_;         // 交易时段判定；freeze/stop 与 bar 边界
                    std::vector<ploutus::signal::signal_t*> signals_;      // SUB_SIG 绑定的因子指针；PUB_SIG 更新 value
                    std::unique_ptr<pricer_mode_t> mode_;                  // 本策略的交易模式；init 时按 pricer_type 建好，之后不变
                    std::shared_ptr<strategy_engine_t> engine_;            // 策略引擎；new_strategy 里建好后不变，调用方线程模式下为空
                    bool shut_down_ = false;                               // 见 shutdown()；持策略锁读写
            };
        }
    }
}

#endif
