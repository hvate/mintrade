/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t 核心实现 — recv 消息分发、exec_mode 路由、订单链、风控与 trading_status 状态机。
 *
 * 线程：有策略引擎时（实盘）行情 / 因子 / 回报都在引擎的事件线程上经 on_*_event 进来；没有时 recv 在 Ss 行情线程
 * （PUB_MKT / PUB_SIG）和 Ts 工作线程（ORD_STS，经 order_handler / losswin 责任链）上直接执行。start/stop/freeze 等来自
 * 控制线程。事件处理与所有公开接口都先拿 strategy_mutex_，策略逻辑因此串行执行；FAST 后台线程例外，见 modes/fast_mode_t.cpp。
 * 初始化（new_strategy → init）不持锁：此时策略尚未对外可见，且订阅会进入 Ss 的锁；有引擎时期间到达的消息先排队。
 * 详见 regression_t.h 类注释与 docs/SIGNAL_TO_ORDER.md。
 *
 * 链路：PUB_MKT → update_time/mkt_status → mode_->on_market（pricer_type 对应的 pricer_mode_t 子类）
 *   → order_handler / losswin_handler → Ts PLC_ORD
 *   → ORD_STS → mode_->on_result → update_trading_status（max_loss 检查）。
 * 初始化见 regression_t_initialization.cpp；各模式的参数与交易逻辑见 modes/（pricer_modes.h）。
 */

#include "signal_logic.h"
#include "regression_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/monitor/alert_center_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;

using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::nano_to_string;
using ploutus::types::market_data_t;
using ploutus::protobuf::order_result_t;


namespace
{
    const char* time_status_name(regression_stat_t::time_status_t status)
    {
        switch (status)
        {
            case regression_stat_t::BEFORE_OPEN:  return "BEFORE_OPEN";
            case regression_stat_t::TRADING_HOUR: return "TRADING_HOUR";
            case regression_stat_t::CLOSE_TIME:   return "CLOSE_TIME";
            case regression_stat_t::AFTER_CLOSE:  return "AFTER_CLOSE";
        }
        return "UNKNOWN";
    }
}

// 私有构造：创建 order_handler_；init/setup_order_chain 由 new_strategy 调用。
regression_t::regression_t(const std::string& strategy_name, std::shared_ptr<sender_i> trade_server, std::shared_ptr<sender_i> signal_server)
  : subscriber_t(signal_server),
    param_(),      // 值初始化：不用信号的模式不读配置，这些字段不能是随机值
    risk_(),
    symbol_(),
    stat_(),
    order_handler_(std::make_shared<order_handler_t>(strategy_name, trade_server, nullptr)),
    exch_time_(0),
    market_data_(nullptr)   // on_pub_* 靠它判断 ACK_MKT 是否已到
{
}

// 根据 trading_hours_ 与 exch_time_ 更新 stat_.time_status；PSEUDO_TRADING 到期恢复 TRADING。
void regression_t::update_time_status()
{
    const auto previous = stat_.time_status;
    if (trading_hours_.is_trading_hour(exch_time_))
    {
        stat_.time_status = regression_stat_t::TRADING_HOUR;
        if (trading_hours_.is_force_close(exch_time_)) stat_.time_status = regression_stat_t::CLOSE_TIME;
    }
    else
    {
        stat_.time_status = regression_stat_t::AFTER_CLOSE;
    }


    if (stat_.time_status != previous)
    {
        PLOUTUS_LOGI("{} time_status changed from={} to={} exchange_time {}", tag_, 
            time_status_name(previous), time_status_name(stat_.time_status), nano_to_string(exch_time_));
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR)
    {

        if (stat_.trading_status == regression_stat_t::PSEUDO_TRADING && exch_time_ > stat_.resume_time) update_status(regression_stat_t::TRADING);
    }
}

// 根据涨跌停与 mid 更新 stat_.mkt_status（NORMAL/SOFT_ALERT/HARD_ALERT/HIT_LIMIT）。
// 行情里的当日涨跌停可用且和手上的不同（启动后第一笔、跨交易日运行）就换上，配置里的只在行情没给时用。
void regression_t::update_mkt_status()
{
    const double max_price = market_data_->max_price;
    const double min_price = market_data_->min_price;
    if (ploutus::types::valid_price_limits(max_price, min_price) && (max_price != symbol_.max_price || min_price != symbol_.min_price))
    {
        PLOUTUS_LOGI("{} max_price {} -> {} min_price {} -> {}", tag_, symbol_.max_price, max_price, symbol_.min_price, min_price);
        symbol_.max_price = max_price;
        symbol_.min_price = min_price;
        if (stat_.mkt_status == regression_stat_t::NO_MAX_MIN) stat_.mkt_status = regression_stat_t::NORMAL;
    }
    else if (stat_.mkt_status == regression_stat_t::NO_MAX_MIN)
    {
        PLOUTUS_LOGE("{} HAS NO_MAX_MIN", tag_);
        return;
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR)
    {
        if (!is_valid(market_data_))
        {
            PLOUTUS_LOGD("{} mkt data hit price limit", tag_);
            stat_.mkt_status = regression_stat_t::HIT_LIMIT;
            return;
        }

        double mid_price = get_mid_px(market_data_);
        if (mid_price > symbol_.max_price - symbol_.hard_alert || mid_price < symbol_.min_price + symbol_.hard_alert)
        {
            stat_.mkt_status = regression_stat_t::HARD_ALERT;
            return;
        }
        
        if (mid_price > symbol_.max_price - symbol_.soft_alert || mid_price < symbol_.min_price + symbol_.soft_alert)
        {
            stat_.mkt_status = regression_stat_t::SOFT_ALERT;
            return;
        }
    }

    stat_.mkt_status = regression_stat_t::NORMAL;
    return;
}

// 把行情消息送进订单责任链；有 losswin 时从链头进入，否则直达 order_handler。
void regression_t::forward_to_order_chain(const msg_t& msg)
{
    if (losswin_handler_)
    {
        losswin_handler_->recv(msg);
        return;
    }

    if (order_handler_) order_handler_->recv(msg);
}

// ORD_STS 经 order_handler 链到达后，仅在终态用累计成交驱动 mode_->on_result。
void regression_t::on_ord_sts(const msg_t& msg)
{
    const auto& result = *static_cast<const order_result_t*>(msg.buf);
    if (!result.done()) return;

    mode_->on_result(result.filled_volume(), result.avg_filled_px());
}

// 组装 order_handler → losswin_handler（可选）→ regression_t 责任链。
void regression_t::setup_order_chain()
{
    if (stat_.use_losswin)
    {
        losswin_handler_ = std::make_shared<losswin_handler_t>(order_handler_);
        order_handler_->set_chain(losswin_handler_, false);
        losswin_handler_->set_chain(shared_from_this());
    }
    else
    {
        order_handler_->set_chain(shared_from_this());
    }
}

// 工厂：（建策略引擎）→ init → setup_order_chain → 认领旧单 →（起事件线程）。ORD 回报路由由每次 send 传入的 receptor 决定。
std::shared_ptr<regression_t> regression_t::new_strategy(const std::string& strategy_name, const std::string& tradingday, std::shared_ptr<sender_i> trade_server,
    std::shared_ptr<sender_i> signal_server, const strategy_engine_config_t& engine_config)
{
    auto strategy = std::shared_ptr<regression_t>(new regression_t(strategy_name, trade_server, signal_server));
    if (engine_config.threaded)
    {
        // 订阅前建好：init 里 SUB_SYM / SUB_SIG 交给 Ss 的就是引擎的行情口；Ts 回报和认领回调也改走引擎
        strategy->engine_ = strategy_engine_t::create(strategy_name, engine_config, strategy.get());
        strategy->order_handler_->use_strategy_engine(strategy->engine_->report_port(), strategy->engine_->poster());
    }

    strategy->init(strategy_name, tradingday);
    // 订单链已装好：向 Ts 认领上次运行的持仓与挂单（Ts 未打开订单流水时立即完成）
    strategy->order_handler_->recover_orders();
    // 起事件线程：初始化期间排队的 ACK、认领结果、行情按到达顺序处理
    if (strategy->engine_) strategy->engine_->start();

    PLOUTUS_LOGI("[regression] new_strategy name={} tradingday={} engine={}", strategy_name, tradingday,
        engine_config.threaded ? strategy_engine_config_t::wait_name(engine_config.wait) : "caller_thread");
    return strategy;
}

regression_t::~regression_t()
{
    // 先停事件线程：引擎回调里用的是 this
    if (engine_) engine_->stop();

    // 没经 shutdown 就析构时，先停掉模式自己的后台任务（FAST 的延迟单），免得它在析构期间还发单
    if (mode_) mode_->shutdown();
}

std::shared_ptr<ploutus::i::receptor_i> regression_t::feed_receptor()
{
    if (engine_) return engine_->feed_port();

    return shared_from_this();
}

// 调用方线程模式的入口：Ss 直接送来的行情 / 因子 / ACK，以及订单责任链末端转来的 ORD_STS。
void regression_t::recv(const msg_t& msg)
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    if (shut_down_) return;

    dispatch(msg, nullptr);
}

void regression_t::on_feed_event(const msg_t& msg, const strategy_feed_frame_t& frame)
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    if (shut_down_) return;

    dispatch(msg, &frame);
}

void regression_t::on_report_event(const msg_t& msg)
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    if (shut_down_) return;

    // 从链头进：order_handler 更新挂单表和持仓后，按需经 losswin 转回 recv（同线程，递归锁）
    order_handler_->recv(msg);
}

void regression_t::on_job_event(const std::function<void()>& job)
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    if (shut_down_) return;

    job();
}

// 消息分发中枢（持策略锁）：ACK_SIG/PUB_SIG 更新 last_signal 后交 mode_->on_signal；PUB_MKT 更新公共状态后交 mode_->on_market；
// ORD_STS 由 order_handler 链转来，交 mode_->on_result。
void regression_t::dispatch(const msg_t& msg, const strategy_feed_frame_t* frame)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:  on_ack_sig(msg);  return;
        case msg_t::ACK_MKT:  on_ack_mkt(msg);  return;
        case msg_t::PUB_MKT:  on_pub_mkt(frame ? frame->tick : nullptr);  return;
        case msg_t::PUB_SIG:  on_pub_sig(frame);  return;
        case msg_t::ORD_STS:  on_ord_sts(msg);  return;
        case msg_t::AKU_MKT:  PLOUTUS_LOGI("{} unsubscribe_market_data", tag_); return;
        case msg_t::AKU_SIG:  PLOUTUS_LOGI("{} unsubscribe_signals", tag_);     return;
        default:
            PLOUTUS_LOGE("{} unexpected msg type {}", tag_, int(msg.type));
            return;
    }
}
 
void regression_t::on_ack_sig(const msg_t& msg)
{
    auto signal = static_cast<signal_t*>(msg.buf);
    if (!signal->is_accept)
    {
        PLOUTUS_LOGE("{} subscribe signal {} FAILED, signal_ready={} (stays INIT)",
                     tag_, signal->name, stat_.signal_ready);
    }
    else
    {
        stat_.signal_ready -= 1;
        // 只记指针，不写：因子缓冲由 Ss 的因子线程写，订阅时新建，时间本来就是 0
        signals_.push_back(signal);
        PLOUTUS_LOGD("{} subscribed signal {} successfully", tag_, signal->name);
    }
    update_trading_status();
}

void regression_t::on_ack_mkt(const msg_t& msg)
{
    auto md = static_cast<market_data_t*>(msg.buf);
    if (!md->is_accept)
    {
        PLOUTUS_LOGE("{} cannot subscribe market data {}", tag_, md->contract);
        return;
    }

    stat_.market_ready = true;
    PLOUTUS_LOGI("{} subscribe market data {} successfully", tag_, md->contract);
    shared_market_data_ = md;
    market_copy_.contract = md->contract;
    market_copy_.is_accept = md->is_accept;
    market_copy_.copy_from(*md);
    // 只清自己副本的时间戳：Ss 的行情缓冲由行情线程写，订阅者不往里写
    // （转发给订单链的 order_handler_t / losswin_handler_t 读的也是该缓冲）
    market_copy_.timestamps.exchange = 0L;
    market_data_ = &market_copy_;
    if (engine_)
    {
        // 有策略引擎时订单链也读私有副本：和策略看到同一条 tick，也不去读 md 线程正在写的缓存行。
        // 副本只在策略线程上写；FAST 后台线程经 order_handler 读到的是逐字段原子 / seqlock 一致的值
        forward_to_order_chain(msg_t{ msg_t::ACK_MKT, &market_copy_ });
    }
    else
    {
        forward_to_order_chain(msg);
    }
    update_trading_status();
}
 
void regression_t::refresh_market(const ploutus::types::market_snapshot_t* tick)
{
    if (tick)
    {
        market_copy_.assign(*tick);
    }
    else
    {
        market_copy_.copy_from(*shared_market_data_);
    }
}

void regression_t::on_pub_mkt(const ploutus::types::market_snapshot_t* tick)
{
    stat_.count += 1;

    if (!market_data_)
    {
        PLOUTUS_LOGW("[regression] market_data_ is null, skipping PUB_MKT");
        return;
    }

    refresh_market(tick);
    const uint64_t md_time = uint64_t(market_data_->timestamps.exchange);

    print_md();
    forward_to_order_chain(msg_t{ msg_t::PUB_MKT, nullptr });
    update_trading_status();

    if (exch_time_ != md_time)
    {
        exch_time_ = md_time;
        update_time_status();
    }
    update_mkt_status();
    mode_->after_update();
    // 行情过期保护：卡顿后补发的积压 tick 不交给交易模式，避免按几秒甚至几十秒前的价格下单
    const bool stale = md_is_stale();
    if (max_md_delay_ns_ > 0 && stat_.time_status == regression_stat_t::TRADING_HOUR)
    {
        md_delay_.record(tag_, market_data_->timestamps.exchange, market_data_->timestamps.dataserver, stale);
    }

    if (stale) return;
    mode_->on_market();
}

void regression_t::on_pub_sig(const strategy_feed_frame_t* frame)
{
    if (!market_data_)
    {
        PLOUTUS_LOGW("[regression] market_data_ is null, skipping PUB_SIG");
        return;
    }
    refresh_market(frame ? frame->tick : nullptr);

    bool updated = false;
    const uint64_t md_time = uint64_t(market_data_->timestamps.exchange);
    PLOUTUS_LOGD("{} recv PUB_SIG msg contract {} timestamp {}", tag_, market_data_->contract, nano_to_string(md_time));

    const uint64_t lastupdate = update_signal(param_.signal_param, updated, frame);
    if (exch_time_ != lastupdate)
    {
        exch_time_ = lastupdate;
        update_time_status();
    }

    if (stat_.use_bigsig && updated) update_bigsig(param_.bigsig_param, param_.signal_param.cmpl_signal);
    mode_->after_update();
    if (md_is_stale()) return;
    mode_->on_signal();
}

bool regression_t::md_is_stale() const 
{
    if (max_md_delay_ns_ == 0 || stat_.time_status != regression_stat_t::TRADING_HOUR) return false;
    return md_delay_monitor_t::delay_of(market_data_->timestamps.exchange, market_data_->timestamps.dataserver) > max_md_delay_ns_;
}

// trading_status 状态机：INIT→READY→TRADING↔PSEUDO_TRADING→STOPPED→INIT。
// 非法转换打 WARN 并返回 false。
bool regression_t::update_status(trading_status_t status)
{
    const auto from = stat_.trading_status;
    if (from == status) return true;

    // 合法转换：INIT→READY（行情+信号就绪）→TRADING↔PSEUDO_TRADING→STOPPED；运行中任一状态可 reset 回 INIT
    bool allowed = false;
    switch (from)
    {
        case regression_stat_t::INIT:
            allowed = status == regression_stat_t::READY && is_ready();
            break;

        case regression_stat_t::READY:
            allowed = status == regression_stat_t::TRADING;
            break;

        case regression_stat_t::TRADING:
            allowed = status == regression_stat_t::STOPPED || status == regression_stat_t::PSEUDO_TRADING
                || status == regression_stat_t::INIT;
            break;

        case regression_stat_t::PSEUDO_TRADING:
            allowed = status == regression_stat_t::TRADING || status == regression_stat_t::STOPPED
                || status == regression_stat_t::INIT;
            break;

        case regression_stat_t::STOPPED:
            allowed = status == regression_stat_t::INIT;
            break;
    }

    if (!allowed)
    {
        PLOUTUS_LOGW("{} status:cannot switch from {} to {}", tag_, status_name(from), status_name(status));
        return false;
    }

    stat_.trading_status = status;
    if (mode_)
    {
        // stop/freeze 可能来自控制线程；FAST 据此关闸
        mode_->on_status_changed(status);
    }
    switch (status)
    {
        case regression_stat_t::PSEUDO_TRADING:
            stat_.resume_time = exch_time_ + stat_.freeze_seconds * 1000000000;
            PLOUTUS_LOGI("{} status changed from={} to={} resume_at={}", tag_, status_name(from), status_name(status),
                nano_to_string(stat_.resume_time));
            break;

        case regression_stat_t::TRADING:
            if (from == regression_stat_t::PSEUDO_TRADING) stat_.resume_time = 0;
            PLOUTUS_LOGI("{} status changed from={} to={}", tag_, status_name(from), status_name(status));
            break;

        case regression_stat_t::INIT:
            stat_.is_start = false;
            PLOUTUS_LOGI("{} status changed from={} to={} is_start=false", tag_, status_name(from), status_name(status));
            break;

        case regression_stat_t::READY:
        case regression_stat_t::STOPPED:
            PLOUTUS_LOGI("{} status changed from={} to={}", tag_, status_name(from), status_name(status));
            break;
    }
    return true;
}

const char* regression_t::status_name(const trading_status_t status)
{
    switch (status)
    {
        case regression_stat_t::INIT:           return "INIT";
        case regression_stat_t::READY:          return "READY";
        case regression_stat_t::TRADING:        return "TRADING";
        case regression_stat_t::PSEUDO_TRADING: return "PSEUDO_TRADING";
        case regression_stat_t::STOPPED:        return "STOPPED";
    }
    return "UNKNOWN";
}

// 推进 INIT→READY→TRADING；TRADING 中检查 max_loss/unrealized_max_loss 并触发 STOP/PSEUDO。
void regression_t::update_trading_status()
{
    switch (stat_.trading_status)
    {
        case regression_stat_t::INIT:
            if (is_ready())
            {
                update_status(regression_stat_t::READY);
                if (stat_.is_start) update_status(regression_stat_t::TRADING);
            }
            break;

        case regression_stat_t::READY:
            if (stat_.is_start) update_status(regression_stat_t::TRADING);
            break;

        case regression_stat_t::PSEUDO_TRADING:
            if (exch_time_ > stat_.resume_time) update_status(regression_stat_t::TRADING);
            break;

        case regression_stat_t::TRADING:
            check_loss_limits();
            break;

        case regression_stat_t::STOPPED:
            break;
    }
}

// TRADING 中检查亏损：触及 max_loss → STOPPED，触及 unrealized_max_loss → PSEUDO_TRADING；无在途时强平。
void regression_t::check_loss_limits()
{
    const auto position = order_handler_->get_position();
    const bool max_loss = position.get_total_theo_pnl() <= -risk_.max_loss;
    const bool unrealized_max_loss = position.theo_u_pnl < -risk_.unrealized_max_loss;
    if (!max_loss && !unrealized_max_loss) return;

    if (max_loss)
    {
        PLOUTUS_LOGW("{} HIT MAX_LOSS! STOPPED at timestamp {}", tag_, nano_to_string(exch_time_));
        ploutus::monitor::raise_alert(ploutus::monitor::severity_t::critical, "strategy:" + stat_.strategy_name, "strategy_max_loss",
            fmt::format("strategy stopped by max_loss theo_pnl={:.2f} max_loss={:.2f} position={} exch_time={}", position.get_total_theo_pnl(),
            risk_.max_loss, position.current_position, nano_to_string(exch_time_)));
        update_status(regression_stat_t::STOPPED);
    }
    else
    {
        PLOUTUS_LOGW("{} HIT UNREALIZED_MAX_LOSS! at timestamp {}", tag_, nano_to_string(exch_time_));
        ploutus::monitor::raise_alert(ploutus::monitor::severity_t::warning, "strategy:" + stat_.strategy_name, "strategy_unrealized_max_loss",
            fmt::format("strategy paused by unrealized_max_loss theo_u_pnl={:.2f} unrealized_max_loss={:.2f} position={} exch_time={}",
            position.theo_u_pnl, risk_.unrealized_max_loss, position.current_position, nano_to_string(exch_time_)));
        update_status(regression_stat_t::PSEUDO_TRADING);
    }

    if (position.theo_position == 0 && position.current_position != 0) close_all_position();
}

// stop/kill 路径：theo=0 且 actual≠0 时 smart_market_order 强平至空仓。
void regression_t::close_all_position()
{
    std::unique_lock<std::recursive_mutex> lock(strategy_mutex_);
    auto position = order_handler_->get_position();
    if (position.current_position == 0) return;
    
    // 有挂单时先撤，避免 theo 卡死无法平仓
    order_handler_->cancel_all_orders();

    PLOUTUS_LOGI("{}[calc_order] signal_val {} orderNum {}", tag_, NAN, order_handler_->get_order_number());

    if (stat_.use_bigsig)
    {
        PLOUTUS_LOGI("{}[bigsig] bigsig_value {} bigsig_time {}", tag_, param_.bigsig_param.bigsig.bigsig_value, nano_to_string(param_.bigsig_param.bigsig.bigsig_time));
    }

    PLOUTUS_LOGW("{}[close_all_pos] mkt_time {} pos {}->{} px {}/{}", tag_, nano_to_string(exch_time_), position.current_position, 0, market_data_->bid[0].price, market_data_->ask[0].price);

    order_handler_->smart_market_order(exch_time_, -position.current_position);
}

// 聚合所有已订阅因子，维护 last_signal（最新快照）与 cmpl_signal（确认快照），
// 返回最新交易所信号时间。
uint64_t regression_t::update_signal(signal_param_t& signal_param, bool& updated, const strategy_feed_frame_t* frame)
{
    updated = false;

    if (!market_data_)
    {
        PLOUTUS_LOGE("{} update_signal: market_data_ is null, skip", tag_);
        return signal_param.last_signal.lastupdate;
    }

    if (signals_.empty())
    {
        PLOUTUS_LOGW("{} update_signal: no signals, skip", tag_);
        return signal_param.last_signal.lastupdate;
    }

    const uint64_t md_time    = market_data_->timestamps.exchange;
    const uint64_t local_time = market_data_->timestamps.dataserver;

    double   val        = 0.0;
    uint64_t last_exch  = 0;
    uint64_t last_local = 0;
    bool     has_valid  = false;

    std::string all_signals;
    std::string updated_signals;

    for (std::size_t index = 0; index < signals_.size(); ++index)
    {
        const signal_t* it = signals_[index];
        if (!it) continue;

        auto coeff_it = sig2coeff_.find(it->name);
        if (coeff_it == sig2coeff_.end())
        {
            // 不要用 sig2coeff_[name] 静默插入 0 权重
            PLOUTUS_LOGE("{} update_signal: missing coefficient for signal {}, skip", tag_, it->name);
            continue;
        }

        // 有策略引擎时用入队时拍下的值；否则现读，value 与时间戳按同一版本读（Ss 在别的行情线程上写）
        const ploutus::signal::signal_snapshot_t* queued = frame ? frame->find(it, index) : nullptr;
        const auto snapshot = queued ? *queued : it->snapshot();
        const double raw = snapshot.value;
        if (!std::isfinite(raw))
        {
            PLOUTUS_LOGW("{} update_signal: invalid value {}={}, skip", tag_, it->name, raw);
            continue;
        }

        // 时间戳取最大，兼容乱序；updated_signals 只记录“最新交易所时间”那批信号
        if (snapshot.time > last_exch)
        {
            last_exch = snapshot.time;
            updated_signals.clear();
        }

        if (snapshot.time == last_exch)
        {
            updated_signals += (updated_signals.empty() ? "" : ", ")
                             + it->name + ": " + std::to_string(raw);
        }

        if (snapshot.local_time > last_local) last_local = snapshot.local_time;

        const double weighted = coeff_it->second * raw;
        val += weighted;
        all_signals += (all_signals.empty() ? "" : ", ")
                     + it->name + ": " + std::to_string(weighted);
        has_valid = true;
    }

    if (!has_valid)
    {
        PLOUTUS_LOGW("{} update_signal: no valid signal, skip", tag_);
        return signal_param.last_signal.lastupdate;
    }

    if (!std::isfinite(val))
    {
        PLOUTUS_LOGE("{} update_signal: aggregated signal is not finite ({}), skip", tag_, val);
        return signal_param.last_signal.lastupdate;
    }

    PLOUTUS_LOGD("{}[received_signal] md_time {} local_time {} signal_lastupdate {} last_local {} signals: {{{}}} [signals] signal_val {} {{{}}}",
        tag_, nano_to_string(md_time), nano_to_string(local_time), nano_to_string(last_exch),
        nano_to_string(last_local), updated_signals, val, all_signals);

    // ---- 1. 构造本轮最新快照（时间戳单调，不覆盖未变化字段）----
    signal_stat_t current = signal_param.last_signal;
    current.lastupdate = std::max(signal_param.last_signal.lastupdate, last_exch);
    current.local_time = std::max(signal_param.last_signal.local_time, last_local);
    current.md_time    = md_time;
    current.mid_px     = get_mid_px(market_data_);
    current.raw_value  = val;

    if (!std::isfinite(current.mid_px) || current.mid_px <= 0)
    {
        PLOUTUS_LOGE("{} update_signal: invalid mid_px {}, keep last_signal", tag_, current.mid_px);
        return signal_param.last_signal.lastupdate;
    }

    if (signal_param.is_delta_model)
    {
        current.signal_value = val;
    }
    else
    {
        if (symbol_.ticksize <= 0)
        {
            PLOUTUS_LOGE("{} update_signal: invalid ticksize {}, keep last_signal", tag_, symbol_.ticksize);
            return signal_param.last_signal.lastupdate;
        }
        const double arg = std::clamp(val / 1000.0, -50.0, 50.0);   // 防 exp 溢出
        current.signal_value = ((std::exp(arg) - 1.0) * current.mid_px) / symbol_.ticksize;
    }

    if (!std::isfinite(current.signal_value))
    {
        PLOUTUS_LOGE("{} update_signal: signal_value is not finite, keep last_signal", tag_);
        return signal_param.last_signal.lastupdate;
    }

    // ---- 单次确认：源是 current，基准是 cmpl_signal ----
    updated = update_cmpl_signal(current.lastupdate, current.local_time,
                                 current, signal_param.cmpl_signal,
                                 signal_param.use_exch_time, tag_);

    // ---- 最后刷新最新快照 ----
    {
        std::lock_guard<std::mutex> snapshot_lock(snapshot_mutex_);
        signal_param.last_signal = current;
    }

    PLOUTUS_LOGD("{}[last_signal] lastupdate {} md_time {} local_time {} signal_val {} raw_val {} mid_px {} updated {}",
        tag_, nano_to_string(signal_param.last_signal.lastupdate),
        nano_to_string(signal_param.last_signal.md_time),
        nano_to_string(signal_param.last_signal.local_time),
        signal_param.last_signal.signal_value,
        signal_param.last_signal.raw_value,
        signal_param.last_signal.mid_px,
        updated);

    return signal_param.last_signal.lastupdate;
}

// 开盘样本估计 bigsig 阈值；超阈值时更新 bigsig_stat_t 并校验 valid_check 连续性。
void regression_t::update_bigsig(bigsig_param_t& param, const signal_stat_t& signal)
{
    double signal_value = (std::isnan(signal.signal_value) ? 0.0 : signal.signal_value);
    if (!param.is_ready && !param.is_fixed_thr)
    {
        sample_signals_.push_back(signal_value);
        if (sample_signals_.size() == param.sample_size)
        {
            std::sort(sample_signals_.begin(), sample_signals_.end());
            param.pos_thr = param.pos_mult * std::abs(sample_signals_.at(param.sample_size-1));
            param.neg_thr = param.neg_mult * std::abs(sample_signals_.at(0));

            PLOUTUS_LOGE("{}[bigsig] signal_lastupdate {} md_time {} bigsig_pos {} " 
                "bigsig_neg {} pos_raw {} pos_mult {} neg_raw {} neg_mult {} px_last {}",
                tag_, nano_to_string(signal.lastupdate), nano_to_string(signal.md_time),
                param.pos_thr, param.neg_thr, sample_signals_.at(param.sample_size-1), param.pos_mult,
                sample_signals_.at(0), param.neg_mult, signal.mid_px);
            param.is_ready = true;
        }
    }

    if (!param.is_ready) return;

    bigsig_stat_t& bigsig = param.bigsig;
    if (signal_value > param.pos_thr || signal_value < -param.neg_thr)
    {
        bigsig.valid = (param.valid_check == 0 ? true : (signal_value * bigsig.bigsig_value > 0 && signal.lastupdate < bigsig.bigsig_time+param.valid_check*1000000000));
        PLOUTUS_LOGI("{}[bigsig_update] valid_check {} signal_value {} "
            "signal_lastupdate {} bigsig_value {} bigsig_time {} bigsig_valid {}",
            tag_, param.valid_check, signal_value, nano_to_string(signal.lastupdate),
            bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), bigsig.valid);

        std::lock_guard<std::mutex> snapshot_lock(snapshot_mutex_);
        bigsig.bigsig_value = signal_value;
        bigsig.md_time = signal.md_time;
        bigsig.bigsig_time = signal.lastupdate;
        bigsig.bigsig_px = signal.mid_px;
    }
}

// 行情已 ACK 且全部因子 ACK_SIG 完成（signal_ready==0）。
bool regression_t::is_ready()
{
    return (stat_.market_ready && stat_.signal_ready == 0);
}

void regression_t::show_status()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    PLOUTUS_LOGC("{}[regression_stat] strategy_name {} tradingday {} "
        "exec_mode {} size {} pricer_type {} trading_status {} time_status {} "
        "mkt_status {} resume_time {} freeze_seconds {} flat_seconds {} "
        "market_ready {} signal_ready {} is_start {} use_signal {} use_bigsig {}",
        tag_, stat_.strategy_name, stat_.tradingday,int(stat_.exec_mode), stat_.size, 
        int(stat_.pricer_type), int(stat_.trading_status), int(stat_.time_status), int(stat_.mkt_status),
        stat_.resume_time, stat_.freeze_seconds, stat_.flat_seconds,
        stat_.market_ready, stat_.signal_ready, stat_.is_start,
        stat_.use_signal, stat_.use_bigsig);
    show_symbol();
    show_param();
    show_risk();
}

void regression_t::show_symbol()
{
    PLOUTUS_LOGC("{}[symbol_info] symbol {} contract {} max_price {} "
        "min_price {} ticksize {} multiplier {} soft_alert {} hard_alert {} max_min_ready {}",
        tag_, symbol_.symbol, symbol_.contract,symbol_.max_price, symbol_.min_price, 
        symbol_.ticksize, symbol_.multiplier, symbol_.soft_alert, symbol_.hard_alert, symbol_.max_min_ready);
}

void regression_t::show_position()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    order_handler_->log();
}

void regression_t::show_pnl()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    if (stat_.use_losswin && losswin_order_id_.size() > 0) losswin_handler_->log_summary(losswin_order_id_);
}

void regression_t::show_risk()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    PLOUTUS_LOGI("{}[risk] max_loss {} unrealized_max_loss {}", tag_, risk_.max_loss, risk_.unrealized_max_loss);
}

void regression_t::print_bigsig_param(const bigsig_param_t& param)
{
    PLOUTUS_LOGI("{}[bigsig_param] is_fixed_thr {} pos_thr {} neg_thr {} pos_mult {} neg_mult {} valid_check {}",
        tag_, param.is_fixed_thr, param.pos_thr, param.neg_thr, param.pos_mult, param.neg_mult, param.valid_check);
}

void regression_t::print_signal_param(const signal_param_t& param)
{
    PLOUTUS_LOGI("{}[signal_param] is_delta_model {} last_signal {} cmpl_signal {}",
        tag_, param.is_delta_model, param.last_signal.signal_value, param.cmpl_signal.signal_value);
}

void regression_t::show_param()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    if (mode_) mode_->show_param();
}

// 置 is_start；若已 READY 则立即切换 TRADING。
void regression_t::start()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    stat_.is_start = true;
    if (stat_.trading_status == regression_stat_t::READY) update_status(regression_stat_t::TRADING);

    PLOUTUS_LOGI("{} start trading_status={}", tag_, int(stat_.trading_status));
}

// 用户暂停：进入 PSEUDO_TRADING（仍收行情/因子）。
void regression_t::freeze()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    PLOUTUS_LOGC("{} FREEZE by user", tag_);
    update_status(regression_stat_t::PSEUDO_TRADING);
}

// 解除 freeze，恢复 TRADING。
void regression_t::unfreeze()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    update_status(regression_stat_t::TRADING);
    PLOUTUS_LOGC("{} UNFREEZE strategy", tag_);
}

// STOPPED；模式要求时（TOP / BAR_INTERVAL 由 losswin 自行收尾，不要求）cancel_all + close_all_position。
void regression_t::shutdown()
{
    // 先停事件线程，不持策略锁：它可能正在等这把锁。之后排队中的事件不再处理
    if (engine_) engine_->stop();

    {
        std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
        if (shut_down_) return;
        shut_down_ = true;
        PLOUTUS_LOGI("{} shutdown trading_status={} contract={}", tag_, int(stat_.trading_status), symbol_.contract);
    }

    // 先关发单口，再停模式自己的后台任务：正在执行的 FAST 延迟单发出的单在这里被丢弃。
    // 不持策略锁：FAST 任务不拿策略锁，但等它结束时也不该挡住别的线程
    order_handler_->shutdown();
    if (mode_) mode_->shutdown();
}

void regression_t::stop()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    update_status(regression_stat_t::STOPPED);
    if (mode_ && mode_->close_on_stop())
    {
        order_handler_->cancel_all_orders();
        close_all_position();
    }

    PLOUTUS_LOGI("{} stop trading_status={} contract={}", tag_, int(stat_.trading_status), symbol_.contract);
    PLOUTUS_LOGC("{} STOP strategy", tag_);
}

// STOPPED + close_all_position；不可恢复。
void regression_t::kill()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    update_status(regression_stat_t::STOPPED);
    close_all_position();
    PLOUTUS_LOGC("{} KILL strategy)", tag_);
}

void regression_t::set_max_loss(double max_loss)
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    PLOUTUS_LOGC("{}[set_max_loss] {} -> {}", tag_, risk_.max_loss, max_loss);
    risk_.max_loss = max_loss;
}

void regression_t::set_trade_size(int trade_size)
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    PLOUTUS_LOGC("{}[set_trade_size] {} -> {}", tag_, stat_.size, trade_size);
    stat_.size = trade_size;
}

double regression_t::get_pnl()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return order_handler_->get_position().get_total_pnl();
}

uint64_t regression_t::get_lastupdate()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return exch_time_;
}

std::string regression_t::get_trade_contract()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return symbol_.contract;
}

bool regression_t::is_stop()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return (stat_.trading_status == regression_stat_t::STOPPED);
}

// 只读 order_handler_ 的持仓拷贝和挂单表（各自加自己的锁），不拿策略锁，不和策略线程抢
int64_t regression_t::get_position()
{
    return order_handler_ ? order_handler_->get_position().current_position : 0;
}

bool regression_t::has_working_orders()
{
    return order_handler_ && order_handler_->has_working_orders();
}

bool regression_t::is_flat()
{
    return get_position() == 0 && !has_working_orders();
}

void regression_t::print_md()
{
    PLOUTUS_LOGI("{}[marketdata] contract {} timestamp {} open {} high {} low {} last {} volume {} bid {}@{} ask {}@{}",
        tag_, market_data_->contract, nano_to_string(uint64_t(market_data_->timestamps.exchange)), double(market_data_->open_price), 
        double(market_data_->highest_price), double(market_data_->lowest_price), double(market_data_->lastprice), market_data_->volume.load(), 
        market_data_->bid[0].volume.load(), double(market_data_->bid[0].price), market_data_->ask[0].volume.load(), double(market_data_->ask[0].price));
}

void regression_t::print_signal(const signal_param_t& param)
{
    PLOUTUS_LOGI("{}[signal] last_lastupdate {} last_value {} cmpl_lastupdate {} cmpl_val {}",
        tag_,
        nano_to_string(param.last_signal.lastupdate), param.last_signal.signal_value,
        nano_to_string(param.cmpl_signal.lastupdate), param.cmpl_signal.signal_value);
}

void regression_t::print_bigsig(const bigsig_stat_t& bigsig)
{
    PLOUTUS_LOGI("{}[bigsig] bigsig_time {} bigsig_value {} bigsig_px {}",
        tag_, nano_to_string(bigsig.bigsig_time), bigsig.bigsig_value, bigsig.bigsig_px);
}

double regression_t::get_slippage()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return order_handler_->get_position().avg_slippage;
}

uint64_t regression_t::get_count()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return stat_.count;
}

double regression_t::get_pos_signal()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return mode_ ? mode_->pos_signal() : NAN;
}

double regression_t::get_neg_signal()
{
    std::lock_guard<std::recursive_mutex> lock(strategy_mutex_);
    return mode_ ? mode_->neg_signal() : NAN;
}
