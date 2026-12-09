/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t 核心实现 — recv 消息分发、exec_mode 路由、订单链、风控与 trading_status 状态机。
 *
 * 线程：非线程安全；recv 由 Ss/Td 回调线程串行驱动；mutex_ 保护 close/take 等同线程重入。
 * 详见 regression_t.h 类注释与 docs/SIGNAL_TO_ORDER.md。
 *
 * 链路：PUB_MKT → update_time/mkt_status → pricer_type 对应 *_md_logic
 *   → order_handler / losswin_handler → Ts PLC_ORD
 *   → ORD_STS → *_result_logic → update_trading_status（max_loss 检查）。
 * 初始化见 regression_t_initialization.cpp；各 exec_mode 逻辑见 regression_t_*_logic.cpp。
 */

#include "signal_logic.h"
#include "regression_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using namespace ploutus::pricer::strategy;

using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::nano_to_string;
using ploutus::types::market_data_t;
using ploutus::protobuf::order_result_t;

/** 私有构造：创建 order_handler_；init/setup_order_chain 由 new_strategy 调用。 */
regression_t::regression_t(const std::string& strategy_name, std::shared_ptr<sender_i> trade_server, std::shared_ptr<sender_i> signal_server)
  : subscriber_t(signal_server),
    order_handler_(std::make_shared<order_handler_t>(strategy_name, trade_server, nullptr))
{
}

/** 根据 trading_hours_ 与 exch_time_ 更新 stat_.time_status；PSEUDO_TRADING 到期恢复 TRADING。 */
void regression_t::update_time_status()
{
    if (trading_hours_.is_trading_hour(exch_time_))
    {
        stat_.time_status = regression_stat_t::TRADING_HOUR;
        if (trading_hours_.is_force_close(exch_time_))
        {
            stat_.time_status = regression_stat_t::CLOSE_TIME;
        }
    }
    else
    {
        stat_.time_status = regression_stat_t::AFTER_CLOSE;
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR)
    {
        if (stat_.trading_status == regression_stat_t::PSEUDO_TRADING && exch_time_ > stat_.resume_time)
        {
            update_status(regression_stat_t::TRADING);
        }
    }
}

/** 根据涨跌停与 mid 更新 stat_.mkt_status（NORMAL/SOFT_ALERT/HARD_ALERT/HIT_LIMIT）。 */
void regression_t::update_mkt_status()
{
    if (stat_.mkt_status == regression_stat_t::NO_MAX_MIN)
    {
        if (md_->max_price > 0 && md_->min_price > 0)
        {
            symbol_.max_price = md_->max_price;
            symbol_.min_price = md_->min_price;
            stat_.mkt_status = regression_stat_t::NORMAL;
            PLOUTUS_LOGI("{} max_price {} min_price {}", LOG_, symbol_.max_price, symbol_.min_price);
        }
        else
        {
            PLOUTUS_LOGE("{} HAS NO_MAX_MIN", LOG_);
            return;
        }
    }

    if (stat_.time_status == regression_stat_t::TRADING_HOUR)
    {
        if (!is_valid(md_))
        {
            PLOUTUS_LOGD("{} mkt data hit price limit", LOG_);
            stat_.mkt_status = regression_stat_t::HIT_LIMIT;
            return;
        }

        double mid_price = get_mid_px(md_);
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

/** 把行情消息送进订单责任链；有 losswin 时从链头进入，否则直达 order_handler。 */
void regression_t::forward_to_order_chain(const msg_t& msg)
{
    if (losswin_handler_)
    {
        losswin_handler_->recv(msg);
        return;
    }

    if (order_handler_)
    {
        order_handler_->recv(msg);
    }
}

/** ORD_STS 经 order_handler 链到达后，仅在终态用累计成交驱动各 pricer 的 result_logic。 */
void regression_t::on_ord_sts(const msg_t& msg)
{
    const auto& result = *static_cast<const order_result_t*>(msg.buf);
    if (!result.done())
    {
        return;
    }

    dispatch_result_logic(result.filled_volume(), result.avg_filled_px());
}

/** 组装 order_handler → losswin_handler（可选）→ regression_t 责任链。 */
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

/** 工厂：init → setup_order_chain。ORD 回报路由由每次 send 传入的 receptor 决定。 */
std::shared_ptr<regression_t> regression_t::new_strategy(const std::string& strategy_name, const std::string& tradingday, std::shared_ptr<sender_i> trade_server, std::shared_ptr<sender_i> signal_server)
{
    auto strategy = std::shared_ptr<regression_t>(new regression_t(strategy_name, trade_server, signal_server));
    strategy->init(strategy_name, tradingday);

    PLOUTUS_LOGI("[regression] new_strategy name={} tradingday={}", strategy_name, tradingday);
    return strategy;
}

regression_t::~regression_t()
{
}

/**
 * 消息分发中枢：ACK_SIG/PUB_SIG 更新 last_signal；PUB_MKT 刷新 md_ 并路由至 *_md_logic；
 * ORD_STS 进入 order_handler 链后转发 *_result_logic。
 */
void regression_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:  on_ack_sig(msg);  return;
        case msg_t::ACK_MKT:  on_ack_mkt(msg);  return;
        case msg_t::PUB_MKT:  on_pub_mkt(msg);  return;
        case msg_t::PUB_SIG:  on_pub_sig(msg);  return;
        case msg_t::ORD_STS:  on_ord_sts(msg);  return;
        case msg_t::AKU_MKT:  PLOUTUS_LOGI("{} [unsubscribe market data]", LOG_); return;
        case msg_t::AKU_SIG:  PLOUTUS_LOGI("{} [unsubscribe signals]", LOG_);     return;
        default:
            PLOUTUS_LOGE("{} unexpected msg type {}", LOG_, int(msg.type));
            return;
    }
}
 
void regression_t::on_ack_sig(const msg_t& msg)
{
    auto signal = static_cast<signal_t*>(msg.buf);
    if (!signal->is_accept)
    {
        PLOUTUS_LOGE("{} subscribe signal {} FAILED, signal_ready={} (stays INIT)",
                     LOG_, signal->name, stat_.signal_ready);
    }
    else
    {
        stat_.signal_ready -= 1;
        signal->time = 0L;
        signals_.push_back(signal);
        PLOUTUS_LOGD("{} subscribed signal {} successfully", LOG_, signal->name);
    }
    update_trading_status();
}

void regression_t::on_ack_mkt(const msg_t& msg)
{
    auto md = static_cast<market_data_t*>(msg.buf);
    if (!md->is_accept)
    {
        PLOUTUS_LOGE("{} cannot subscribe market data {}", LOG_, md->contract);
        return;
    }

    stat_.market_ready = true;
    PLOUTUS_LOGI("{} subscribe market data {} successfully", LOG_, md->contract);
    md_ = md;
    md_->timestamps.exchange = 0L;
    forward_to_order_chain(msg);
    update_trading_status();
}
 
void regression_t::on_pub_mkt(const msg_t& msg)
{
    stat_.count += 1;

    if (!md_)
    {
        PLOUTUS_LOGW("[regression_t] md_ is null, skipping PUB_MKT");
        return;
    }

    const uint64_t md_time = uint64_t(md_->timestamps.exchange);
    PLOUTUS_LOGD("{} recv PUB_MKT msg contract {} timestamp {}",
                 LOG_, md_->contract, nano_to_string(md_time));

    print_md();
    forward_to_order_chain(msg);
    update_trading_status();

    if (exch_time_ != md_time)
    {
        exch_time_ = md_time;
        update_time_status();
    }
    update_mkt_status();

    dispatch_md_logic();
}

void regression_t::on_pub_sig(const msg_t& msg)
{
    if (!md_)
    {
        PLOUTUS_LOGW("[regression_t] md_ is null, skipping PUB_SIG");
        return;
    }

    bool updated = false;
    const uint64_t md_time = uint64_t(md_->timestamps.exchange);
    PLOUTUS_LOGD("{} recv PUB_SIG msg contract {} timestamp {}", LOG_, md_->contract, nano_to_string(md_time));

    const uint64_t lastupdate = update_signal(param_.signal_param, updated);
    if (exch_time_ != lastupdate)
    {
        exch_time_ = lastupdate;
        update_time_status();
    }

    if (stat_.use_bigsig && updated)
    {
        update_bigsig(param_.bigsig_param, param_.signal_param.cmpl_signal);
    }

    switch (stat_.pricer_type)
    {
        case regression_stat_t::EARLY_NEXT_TICK_MR: fast_signal_logic();      break;
        case regression_stat_t::SAME_TICK_TAKER:    same_tick_signal_logic(); break;
        default: break;
    }
}


void regression_t::dispatch_md_logic()
{
    switch (stat_.pricer_type)
    {
        case regression_stat_t::NEXT_TICK_MR:
        case regression_stat_t::NEXT_TICK_MR_BIG_SIG: take_md_logic();              break;
        case regression_stat_t::SAME_TICK_TAKER:      same_tick_md_logic();         break;
        case regression_stat_t::SAME_TICK_PATS:       pats_md_logic();              break;
        case regression_stat_t::EARLY_NEXT_TICK_MR:   fast_md_logic();              break;
        case regression_stat_t::NEXT_TICK_SWING:      swing_md_logic();             break;
        case regression_stat_t::BAR_INTERVAL:         bar_interval_md_logic();      break;
        case regression_stat_t::VOLUME_REVERSE:       volume_reverse_md_logic();    break;
        case regression_stat_t::VOLUME_BAR:           volume_bar_md_logic();        break;
        case regression_stat_t::NEXT_TICK_TOP:        top_md_logic();               break;
        case regression_stat_t::DAILY_PLAIN:          daily_plain_md_logic();       break;
        case regression_stat_t::BAR_TOP:              bartop_md_logic();            break;
        case regression_stat_t::INTRADAY_VOLUME:      intraday_volume_md_logic();   break;
        default:
            PLOUTUS_LOGW("{} unhandled pricer_type {} on PUB_MKT", LOG_, int(stat_.pricer_type));
            break;
    }
}


void regression_t::dispatch_result_logic(int64_t filled_volume, double filled_px)
{
    switch (stat_.pricer_type)
    {
        case regression_stat_t::NEXT_TICK_MR:
        case regression_stat_t::SAME_TICK_TAKER:      
        case regression_stat_t::BAR_TOP:              bartop_result_logic(filled_volume, filled_px);          break;
        case regression_stat_t::NEXT_TICK_MR_BIG_SIG: take_result_logic(filled_volume, filled_px);            break;
        case regression_stat_t::SAME_TICK_PATS:       pats_result_logic(filled_volume, filled_px);            break;
        case regression_stat_t::EARLY_NEXT_TICK_MR:   fast_result_logic(filled_volume, filled_px);            break;
        case regression_stat_t::NEXT_TICK_SWING:      swing_result_logic(filled_volume, filled_px);           break;
        case regression_stat_t::BAR_INTERVAL:         bar_interval_result_logic(filled_volume, filled_px);    break;
        case regression_stat_t::VOLUME_BAR:           volume_bar_result_logic(filled_volume, filled_px);      break;
        case regression_stat_t::VOLUME_REVERSE:       volume_reverse_result_logic(filled_volume, filled_px);  break;
        case regression_stat_t::NEXT_TICK_TOP:        top_result_logic(filled_volume, filled_px);             break;
        case regression_stat_t::DAILY_PLAIN:          daily_plain_result_logic(filled_volume, filled_px);     break;
        case regression_stat_t::INTRADAY_VOLUME:      intraday_volume_result_logic(filled_volume, filled_px); break;
        default:
            PLOUTUS_LOGW("{} unhandled pricer_type {} on ORD_STS", LOG_, int(stat_.pricer_type));
            break;
    }
}


/**
 * trading_status 状态机：INIT→READY→TRADING↔PSEUDO_TRADING→STOPPED→INIT。
 * 非法转换打 WARN 并返回 false。
 */
bool regression_t::update_status(int status)
{
    if (stat_.trading_status == status)
    {
        return true;
    }

    // INIT → READY（行情+信号均就绪）
    if (stat_.trading_status == regression_stat_t::INIT)
    {
        if (status == regression_stat_t::READY && is_ready())
        {
            stat_.trading_status = regression_stat_t::READY;
            PLOUTUS_LOGI("{} status:INIT->READY", LOG_);
            return true;
        }
    }

    // READY → TRADING（start 或 is_start 触发）
    if (stat_.trading_status == regression_stat_t::READY)
    {
        if (status == regression_stat_t::TRADING)
        {
            stat_.trading_status = regression_stat_t::TRADING;
            PLOUTUS_LOGI("{} status:READY->TRADING", LOG_);
            return true;
        }
    }

    // TRADING → STOPPED（max_loss/stop）| PSEUDO_TRADING（unrealized_max_loss）| INIT（reset）
    if (stat_.trading_status == regression_stat_t::TRADING)
    {
        if (status == regression_stat_t::STOPPED)
        {
            stat_.trading_status = regression_stat_t::STOPPED;
            PLOUTUS_LOGI("{} status:TRADING->STOPPED", LOG_);
            return true;
        }
        else if (status == regression_stat_t::PSEUDO_TRADING) 
        {
            stat_.trading_status = regression_stat_t::PSEUDO_TRADING;
            stat_.resume_time = exch_time_ + stat_.freeze_seconds * 1000000000;
            PLOUTUS_LOGI("{} status:TRADING->PSEUDO_TRADING. Resume at timesstamp {}", LOG_, nano_to_string(stat_.resume_time));
            return true;
        }
        else if (status == regression_stat_t::INIT) 
        {
            stat_.trading_status = regression_stat_t::INIT;
            stat_.is_start = false;
            PLOUTUS_LOGI("{} status:TRADING->INIT reset is_start_ {} ", LOG_, stat_.is_start);
            return true;
        }
    }

    // PSEUDO_TRADING → TRADING（resume_time 到期）| STOPPED | INIT
    if (stat_.trading_status == regression_stat_t::PSEUDO_TRADING)
    {
        if (status == regression_stat_t::TRADING)
        {
            stat_.resume_time = 0;
            stat_.trading_status = regression_stat_t::TRADING;
            PLOUTUS_LOGI("{} status:PSEUDO_TRADING->TRADING/reset resume time", LOG_);
            return true;
        }
        else if(status == regression_stat_t::STOPPED)
        {
            stat_.trading_status = regression_stat_t::STOPPED;
            PLOUTUS_LOGI("{} status:PSEUDO_TRADING->STOPPED", LOG_);
            return true;
        }
        else if(status == regression_stat_t::INIT) 
        {
            stat_.trading_status = regression_stat_t::INIT;
            stat_.is_start = false;
            PLOUTUS_LOGI("{} status:PSEUDO_TRADING->INIT reset is_start_ {}", LOG_, stat_.is_start);
            return true;
        }
    }

    // STOPPED → INIT（reset）
    if (stat_.trading_status == regression_stat_t::STOPPED)
    {
        if (status == regression_stat_t::INIT)
        {
            stat_.trading_status = regression_stat_t::INIT;
            stat_.is_start = false;
            PLOUTUS_LOGI("{} status:STOPPED->INIT reset is_start_ {} ", LOG_, stat_.is_start);
            return true;
        }
    }

    PLOUTUS_LOGW("{} status:cannot switch from {} to {}", LOG_, int(stat_.trading_status), int(status));
    return false;
}

/** 推进 INIT→READY→TRADING；TRADING 中检查 max_loss/unrealized_max_loss 并触发 STOP/PSEUDO。 */
void regression_t::update_trading_status()
{
    if (stat_.trading_status == regression_stat_t::INIT)
    {
        if (is_ready())
        {
            update_status(regression_stat_t::READY);
            if (stat_.is_start)
            {
                update_status(regression_stat_t::TRADING);
            }
        }
        return;
    }
    else if (stat_.trading_status == regression_stat_t::READY)
    {
        if (stat_.is_start)
        {
            update_status(regression_stat_t::TRADING);
        }
        return;
    }

    if (stat_.trading_status == regression_stat_t::STOPPED)
    {
        return;
    }
    else if (stat_.trading_status == regression_stat_t::PSEUDO_TRADING)
    {
        if (exch_time_ > stat_.resume_time)
        {
            update_status(regression_stat_t::TRADING);
        }
        return;
    }
    else if (stat_.trading_status == regression_stat_t::TRADING)
    {

        bool max_loss = false;
        bool unrealized_max_loss = false;
        auto position = order_handler_->get_position();

        max_loss = (position.get_total_theo_pnl() <= -risk_.max_loss);
        unrealized_max_loss = (position.theo_u_pnl < -risk_.unrealized_max_loss);

        if (max_loss)
        {
            PLOUTUS_LOGW("{} HIT MAX_LOSS! STOPPED at timestamp {}", LOG_, nano_to_string(exch_time_));
            update_status(regression_stat_t::STOPPED);
            if (position.theo_position == 0 && position.current_position != 0)
            {
                close_all_position();
            }
        }
        else if (unrealized_max_loss)
        {
            PLOUTUS_LOGW("{} HIT UNREALIZED_MAX_LOSS! at timestamp {}", LOG_, nano_to_string(exch_time_));
            update_status(regression_stat_t::PSEUDO_TRADING);
            if (position.theo_position == 0 && position.current_position != 0)
            {
                close_all_position();
            }
        }
        return;
    }
}

/** stop/kill 路径：theo=0 且 actual≠0 时 smart_market_order 强平至空仓。 */
void regression_t::close_all_position()
{
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    auto position = order_handler_->get_position();
    if (position.current_position == 0)
    {
        return;
    }
    
    // 有挂单时先撤，避免 theo 卡死无法平仓
    order_handler_->cancel_all_orders();

    PLOUTUS_LOGI("{} [calc_order] signal_val {} orderNum {} ", LOG_, NAN, order_handler_->get_order_number());

    if (stat_.use_bigsig)
    {
        PLOUTUS_LOGI("{} [bigsig] bigsig_value {} bigsig_time {}", LOG_, param_.bigsig_param.bigsig.bigsig_value, nano_to_string(param_.bigsig_param.bigsig.bigsig_time));
    }

    PLOUTUS_LOGW("{} [close_all_pos] mkt_time {} pos {}->{} px {}/{}", LOG_, nano_to_string(exch_time_), position.current_position, 0, md_->bid[0].price, md_->ask[0].price);

    order_handler_->smart_market_order(exch_time_, -position.current_position);
}


/**
 * 聚合所有已订阅因子，维护 last_signal（最新快照）与 cmpl_signal（确认快照），
 * 返回最新交易所信号时间。
 */
uint64_t regression_t::update_signal(signal_param_t& signal_param, bool& updated)
{
    updated = false;

    if (!md_)
    {
        PLOUTUS_LOGE("{} update_signal: md_ is null, skip", LOG_);
        return signal_param.last_signal.lastupdate;
    }

    if (signals_.empty())
    {
        PLOUTUS_LOGW("{} update_signal: no signals, skip", LOG_);
        return signal_param.last_signal.lastupdate;
    }

    const uint64_t md_time    = md_->timestamps.exchange;
    const uint64_t local_time = md_->timestamps.dataserver;

    double   val        = 0.0;
    uint64_t last_exch  = 0;
    uint64_t last_local = 0;
    bool     has_valid  = false;

    std::string all_signals;
    std::string updated_signals;

    for (auto& it : signals_)
    {
        if (!it)
        {
            continue;
        }

        auto coeff_it = sig2coeff_.find(it->name);
        if (coeff_it == sig2coeff_.end())
        {
            // 不要用 sig2coeff_[name] 静默插入 0 权重
            PLOUTUS_LOGE("{} update_signal: missing coefficient for signal {}, skip", LOG_, it->name);
            continue;
        }

        const double raw = double(it->value);
        if (!std::isfinite(raw))
        {
            PLOUTUS_LOGW("{} update_signal: invalid value {}={}, skip", LOG_, it->name, raw);
            continue;
        }

        // 时间戳取最大，兼容乱序；updated_signals 只记录“最新交易所时间”那批信号
        if (it->time > last_exch)
        {
            last_exch = it->time;
            updated_signals.clear();
        }
        if (it->time == last_exch)
        {
            updated_signals += (updated_signals.empty() ? "" : ", ")
                             + it->name + ": " + std::to_string(raw);
        }
        if (it->local_time > last_local)
        {
            last_local = it->local_time;
        }

        const double weighted = coeff_it->second * raw;
        val += weighted;
        all_signals += (all_signals.empty() ? "" : ", ")
                     + it->name + ": " + std::to_string(weighted);
        has_valid = true;
    }

    if (!has_valid)
    {
        PLOUTUS_LOGW("{} update_signal: no valid signal, skip", LOG_);
        return signal_param.last_signal.lastupdate;
    }

    if (!std::isfinite(val))
    {
        PLOUTUS_LOGE("{} update_signal: aggregated signal is not finite ({}), skip", LOG_, val);
        return signal_param.last_signal.lastupdate;
    }

    PLOUTUS_LOGD("{} [received_signal] md_time {} local_time {} signal_lastupdate {} last_local {} signals: {{{}}} [signals] signal_val {} {{{}}}",
        LOG_, nano_to_string(md_time), nano_to_string(local_time), nano_to_string(last_exch),
        nano_to_string(last_local), updated_signals, val, all_signals);

    // ---- 1. 构造本轮最新快照（时间戳单调，不覆盖未变化字段）----
    signal_stat_t current = signal_param.last_signal;
    current.lastupdate = std::max(signal_param.last_signal.lastupdate, last_exch);
    current.local_time = std::max(signal_param.last_signal.local_time, last_local);
    current.md_time    = md_time;
    current.mid_px     = get_mid_px(md_);
    current.raw_value  = val;

    if (!std::isfinite(current.mid_px) || current.mid_px <= 0)
    {
        PLOUTUS_LOGE("{} update_signal: invalid mid_px {}, keep last_signal", LOG_, current.mid_px);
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
            PLOUTUS_LOGE("{} update_signal: invalid ticksize {}, keep last_signal", LOG_, symbol_.ticksize);
            return signal_param.last_signal.lastupdate;
        }
        const double arg = std::clamp(val / 1000.0, -50.0, 50.0);   // 防 exp 溢出
        current.signal_value = ((std::exp(arg) - 1.0) * current.mid_px) / symbol_.ticksize;
    }

    if (!std::isfinite(current.signal_value))
    {
        PLOUTUS_LOGE("{} update_signal: signal_value is not finite, keep last_signal", LOG_);
        return signal_param.last_signal.lastupdate;
    }

    // ---- 单次确认：源是 current，基准是 cmpl_signal ----
    updated = update_cmpl_signal(current.lastupdate, current.local_time,
                                 current, signal_param.cmpl_signal,
                                 signal_param.use_exch_time, LOG_);

    // ---- 最后刷新最新快照 ----
    signal_param.last_signal = current;

    PLOUTUS_LOGD("{} [last_signal] lastupdate {} md_time {} local_time {} signal_val {} raw_val {} mid_px {} updated {}",
        LOG_, nano_to_string(signal_param.last_signal.lastupdate),
        nano_to_string(signal_param.last_signal.md_time),
        nano_to_string(signal_param.last_signal.local_time),
        signal_param.last_signal.signal_value,
        signal_param.last_signal.raw_value,
        signal_param.last_signal.mid_px,
        updated);

    return signal_param.last_signal.lastupdate;
}


/** 开盘样本估计 bigsig 阈值；超阈值时更新 bigsig_stat_t 并校验 valid_check 连续性。 */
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

            PLOUTUS_LOGE("{} [bigsig] signal_lastupdate {} md_time {} bigsig_pos {} " 
                "bigsig_neg {} pos_raw {} pos_mult {} neg_raw {} neg_mult {} px_last {}",
                LOG_, nano_to_string(signal.lastupdate), nano_to_string(signal.md_time),
                param.pos_thr, param.neg_thr, sample_signals_.at(param.sample_size-1), param.pos_mult,
                sample_signals_.at(0), param.neg_mult, signal.mid_px);
            param.is_ready = true;
        }
    }

    if (!param.is_ready)
    {
        return;
    }

    bigsig_stat_t& bigsig = param.bigsig;
    if (signal_value > param.pos_thr || signal_value < -param.neg_thr)
    {
        bigsig.valid = (param.valid_check == 0 ? true : (signal_value * bigsig.bigsig_value > 0 && signal.lastupdate < bigsig.bigsig_time+param.valid_check*1000000000));
        PLOUTUS_LOGI("{} [bigsig_update] valid_check {} signal_value {} "
            "signal_lastupdate {} bigsig_value {} bigsig_time {} bigsig_valid {}",
            LOG_, param.valid_check, signal_value, nano_to_string(signal.lastupdate),
            bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), bigsig.valid);

        bigsig.bigsig_value = signal_value;
        bigsig.md_time = signal.md_time;
        bigsig.bigsig_time = signal.lastupdate;
        bigsig.bigsig_px = signal.mid_px;
    }
}

/** 行情已 ACK 且全部因子 ACK_SIG 完成（signal_ready==0）。 */
bool regression_t::is_ready()
{
    return (stat_.market_ready && stat_.signal_ready == 0);
}

void regression_t::show_status()
{
    PLOUTUS_LOGC("{} [regression_stat] strategy_name {} tradingday {} "
        "exec_mode {} size {} pricer_type {} trading_status {} time_status {} "
        "mkt_status {} resume_time {} freeze_seconds {} flat_seconds {} "
        "market_ready {} signal_ready {} is_start {} use_signal {} use_bigsig {}",
        LOG_, stat_.strategy_name, stat_.tradingday,int(stat_.exec_mode), stat_.size, 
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
    PLOUTUS_LOGC("{} [symbol_info] symbol {} contract {} max_price {} "
        "min_price {} ticksize {} multiplier {} soft_alert {} hard_alert {} max_min_ready {} ",
        LOG_, symbol_.symbol, symbol_.contract,symbol_.max_price, symbol_.min_price, 
        symbol_.ticksize, symbol_.multiplier, symbol_.soft_alert, symbol_.hard_alert, symbol_.max_min_ready);
}

void regression_t::show_position()
{
    order_handler_->log();
}

void regression_t::show_pnl()
{
    if (stat_.use_losswin && losswin_order_id_.size() > 0)
    {
        losswin_handler_->log_summary(losswin_order_id_);
    }
}

void regression_t::show_risk()
{
    PLOUTUS_LOGI("{} [risk] max_loss {} unrealized_max_loss {}", LOG_, risk_.max_loss, risk_.unrealized_max_loss);
}

void regression_t::print_bigsig_param(const bigsig_param_t& param)
{
    PLOUTUS_LOGI("{} [bigsig_param] is_fixed_thr {} pos_thr {} neg_thr {} pos_mult {} neg_mult {} valid_check {}",
        LOG_, param.is_fixed_thr, param.pos_thr, param.neg_thr, param.pos_mult, param.neg_mult, param.valid_check);
}

void regression_t::print_signal_param(const signal_param_t& param)
{
    PLOUTUS_LOGI("{} [signal_param] is_delta_model {} last_signal {} cmpl_signal {}",
        LOG_, param.is_delta_model, param.last_signal.signal_value, param.cmpl_signal.signal_value);
}

void regression_t::print_param(const daily_param_t& param)
{
    PLOUTUS_LOGI("{} [daily_param] ma5 {} mr_ratio {} ma_ratio {} volume_prev1 {} volume_prev2 {} volume_ratio {} "
        "take {} low_take {} capital {} stop_loss {} px_enter {} score {} position {} fund_bias {} done {}",
        LOG_, param.ma5, param.mr_ratio, param.ma_ratio,
        param.volume_prev1, param.volume_prev2, param.volume_ratio,
        param.take, param.low_take, param.capital, param.stop_loss,
        param.px_enter, param.score, param.pos, param.fund_bias, param.done);
}

void regression_t::print_param(const take_param_t& param)
{
    PLOUTUS_LOGI("{} [take_param] take {} low_take {}", LOG_, param.take, param.low_take);
}

void regression_t::print_param(const swing_param_t& param)
{
    PLOUTUS_LOGI("{} [swing_param] stop_loss {} take_profit {}", LOG_, param.stop_loss, param.take_profit);
}

void regression_t::print_param(const bar_interval_param_t& param)
{
    PLOUTUS_LOGI("{} [bar_interval_param] take {} standardized {} adjust {} {} {} {} {} "
        "stop_loss {} take_profit {} top_size {} checkpoints {} {} {} {} {} {} {} {} {} {} pos_thresh {} neg_thresh {}",
        LOG_, param.take, param.standardized, param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4], param.stop_loss, param.take_profit,
        param.top_size, nano_to_string(param.checkpoints[0]), nano_to_string(param.checkpoints[1]),
        nano_to_string(param.checkpoints[2]), nano_to_string(param.checkpoints[3]), nano_to_string(param.checkpoints[4]),
        nano_to_string(param.checkpoints[5]), nano_to_string(param.checkpoints[6]), nano_to_string(param.checkpoints[7]),
        nano_to_string(param.checkpoints[8]), nano_to_string(param.checkpoints[9]), param.pos_thresh, param.neg_thresh);
}

void regression_t::print_param(const volume_reverse_param_t& param)
{
    PLOUTUS_LOGI("{} [volume_reverse_param] mean_take {} px_take {} std_take {} "
        "adjust {} {} {} {} {} stop_loss {} take_profit {} checkpoints {} " 
        "{} {} {} {} {} {} {} {} {} base_volume_time {} volume_thresh {} trade_logic {}",
        LOG_, param.mean_take, param.px_take, param.std_take,
        param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4],
        param.stop_loss, param.take_profit,
        nano_to_string(param.checkpoints[0]),
        nano_to_string(param.checkpoints[1]),
        nano_to_string(param.checkpoints[2]),
        nano_to_string(param.checkpoints[3]),
        nano_to_string(param.checkpoints[4]),
        nano_to_string(param.checkpoints[5]),
        nano_to_string(param.checkpoints[6]),
        nano_to_string(param.checkpoints[7]),
        nano_to_string(param.checkpoints[8]),
        nano_to_string(param.checkpoints[9]),
        nano_to_string(param.base_volume_time),
        param.volume_thresh, param.trade_logic);
}

void regression_t::print_param(const volume_bar_param_t& param)
{
    PLOUTUS_LOGI("{} [volume_bar_param] mean_take {} px_take {} "
        "top_take {} topstd_take {} adjust {} {} {} {} {} stop_loss {} " 
        "take_profit {} max_trades {} night_volume {} volume_thresh {} trade_logic {}",
        LOG_, param.mean_take, param.px_take, param.top_take, param.topstd_take,
        param.adjust[0], param.adjust[1], param.adjust[2], param.adjust[3], 
        param.adjust[4], param.stop_loss, param.take_profit, param.max_trades,
        param.night_volume, param.volume_thresh, param.trade_logic);
}

void regression_t::print_param(const top_param_t& param)
{
    PLOUTUS_LOGI("{} [top_param] take {} trade_logic {} px_move {} adjust {} {} {} {} "
        "{} stop_loss {} take_profit {} top_size {} sample_stime {} sample_etime {} flat_time {}"
        " pos_thresh {} neg_thresh {} volume_reverse_ratio {} check_points_flatten {} {} {} {} {}",
        LOG_, param.take, param.trade_logic, param.px_move,
        param.adjust[0], param.adjust[1], param.adjust[2], param.adjust[3], 
        param.adjust[4], param.stop_loss, param.take_profit, param.top_size,
        nano_to_string(param.sample_stime), nano_to_string(param.sample_etime),
        nano_to_string(param.flat_time), param.pos_thresh, param.neg_thresh,
        param.volume_reverse_ratio, nano_to_string(param.check_points_flatten[0]),
        nano_to_string(param.check_points_flatten[1]), nano_to_string(param.check_points_flatten[2]),
        nano_to_string(param.check_points_flatten[3]), nano_to_string(param.check_points_flatten[4]));
}

void regression_t::print_param(const bartop_param_t& param, uint64_t barsize)
{
    PLOUTUS_LOGI("{}[bartop_param] barsize {} take {} stop_loss {} take_profit {} top_size {}",
        LOG_, barsize, param.take, param.stop_loss, param.take_profit, param.top_size);
}

void regression_t::print_param(const intraday_volume_param_t& param)
{
    PLOUTUS_LOGI("{}[intraday_volume_param] open_volume_time {} open_volume {} "
        "base_volume_time {} base_volume {} stop_loss {} {} {} {} {} take_profit {} {} "
        "{} {} {} size {} {} {} {} {} check_points {} {} {} {} {} volume_thresh {} {} {} {} {} terminate {}",
        LOG_, nano_to_string(param.open_volume_time), param.open_volume,
        nano_to_string(param.base_volume_time), param.base_volume, param.stop_loss[0],
        param.stop_loss[1], param.stop_loss[2], param.stop_loss[3], param.stop_loss[4],
        param.take_profit[0], param.take_profit[1], param.take_profit[2], param.take_profit[3],
        param.take_profit[4], param.size[0], param.size[1], param.size[2], param.size[3], param.size[4],
        nano_to_string(param.check_points[0]), nano_to_string(param.check_points[1]), nano_to_string(param.check_points[2]),
        nano_to_string(param.check_points[3]), nano_to_string(param.check_points[4]), param.volume_thresh[0], param.volume_thresh[1],
        param.volume_thresh[2], param.volume_thresh[3], param.volume_thresh[4], param.terminate);
}

void regression_t::show_param()
{
    if (param_.type == param_t::TAKE)
    {
        print_param(param_.data.take);
        print_signal_param(param_.signal_param);
        print_bigsig_param(param_.bigsig_param);
    }
    else if (param_.type == param_t::SWING)
    {
        print_param(param_.data.swing);
        print_signal_param(param_.signal_param);
        print_bigsig_param(param_.bigsig_param);
    }
    else if (param_.type == param_t::BAR_INTERVAL)
    {
        print_param(param_.data.bar_interval);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type == param_t::VOLUME_REVERSE)
    {
        print_param(param_.data.volume_reverse);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type == param_t::VOLUME_BAR)
    {
        print_param(param_.data.volume_bar);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type == param_t::TOP)
    {
        print_param(param_.data.top);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type == param_t::DAILY)
    {
        print_param(param_.data.daily);
    }
    else if (param_.type == param_t::BARTOP)
    {
        print_param(param_.data.bartop, param_.bar_size);
    }
    else if (param_.type == param_t::INTRADAY_VOLUME)
    {
        print_param(param_.data.intraday_volume);
    }
    else
    {
        PLOUTUS_LOGD("{} param_.type {}", LOG_, param_.type);
    }
}

/** 置 is_start；若已 READY 则立即切换 TRADING。 */
void regression_t::start()
{
    stat_.is_start = true;
    if (stat_.trading_status == regression_stat_t::READY)
    {
        update_status(regression_stat_t::TRADING);
    }

    PLOUTUS_LOGI("{} start trading_status={}", LOG_, int(stat_.trading_status));
}

/** 用户暂停：进入 PSEUDO_TRADING（仍收行情/因子）。 */
void regression_t::freeze()
{
    PLOUTUS_LOGC("{} FREEZE by user", LOG_);
    update_status(regression_stat_t::PSEUDO_TRADING);
}

/** 解除 freeze，恢复 TRADING。 */
void regression_t::unfreeze()
{
    update_status(regression_stat_t::TRADING);
    PLOUTUS_LOGC("{} UNFREEZE strategy", LOG_);
}

/** STOPPED；非 TOP/BAR_INTERVAL 时 cancel_all + close_all_position。 */
void regression_t::stop()
{
    update_status(regression_stat_t::STOPPED);
    if (stat_.pricer_type != regression_stat_t::NEXT_TICK_TOP && stat_.pricer_type != regression_stat_t::BAR_INTERVAL)
    {
        order_handler_->cancel_all_orders();
        close_all_position();
    }

    PLOUTUS_LOGI("{} stop trading_status={} contract={}", LOG_, int(stat_.trading_status), symbol_.contract);
    PLOUTUS_LOGC("{} STOP strategy", LOG_);
}

/** STOPPED + close_all_position；不可恢复。 */
void regression_t::kill()
{
    update_status(regression_stat_t::STOPPED);
    close_all_position();
    PLOUTUS_LOGC("{} KILL strategy)", LOG_);
}

void regression_t::set_max_loss(double max_loss)
{
    PLOUTUS_LOGC("{} [set max_loss]: {} -> {}", LOG_, risk_.max_loss, max_loss);
    risk_.max_loss = max_loss;
}

void regression_t::set_trade_size(int trade_size)
{
    PLOUTUS_LOGC("{} [set trade_size]: {} -> {}", LOG_, stat_.size, trade_size);
    stat_.size = trade_size;
}

double regression_t::get_pnl()
{
    return order_handler_->get_position().get_total_pnl();
}

uint64_t regression_t::get_lastupdate()
{
    return exch_time_;
}

std::string regression_t::get_trade_contract()
{
    return symbol_.contract;
}

bool regression_t::is_stop()
{
    return (stat_.trading_status == regression_stat_t::STOPPED);
}

void regression_t::print_md()
{
    PLOUTUS_LOGI("{} [marketdata] contract {} timestamp {} open {} high {} low {} last {} volume {} bid {}@{} ask {}@{}",
        LOG_, md_->contract, nano_to_string(uint64_t(md_->timestamps.exchange)), double(md_->open_price), 
        double(md_->highest_price), double(md_->lowest_price), double(md_->lastprice), md_->volume.load(), 
        md_->bid[0].volume.load(), double(md_->bid[0].price), md_->ask[0].volume.load(), double(md_->ask[0].price));
}

void regression_t::print_signal(const signal_param_t& param)
{
    PLOUTUS_LOGI("{} [signal] last_lastupdate {} last_value {} cmpl_lastupdate {} cmpl_val {} ",
        LOG_,
        nano_to_string(param.last_signal.lastupdate), param.last_signal.signal_value,
        nano_to_string(param.cmpl_signal.lastupdate), param.cmpl_signal.signal_value);
}

void regression_t::print_bigsig(const bigsig_stat_t& bigsig)
{
    PLOUTUS_LOGI("{} [bigsig] bigsig_time {} bigsig_value {} bigsig_px {}",
        LOG_, nano_to_string(bigsig.bigsig_time), bigsig.bigsig_value, bigsig.bigsig_px);
}

double regression_t::get_slippage()
{
    return order_handler_->get_position().avg_slippage;
}

uint64_t regression_t::get_count()
{
    return stat_.count;
}

double regression_t::get_pos_signal()
{
    if (stat_.pricer_type == regression_stat_t::NEXT_TICK_TOP)
    {
        return param_.data.top.pos_signal;
    }
    else if (stat_.pricer_type == regression_stat_t::VOLUME_BAR)
    {
        return param_.data.volume_bar.pos_signal;
    }
    else if (stat_.pricer_type == regression_stat_t::VOLUME_REVERSE)
    {
        return param_.data.volume_reverse.pos_signal;
    }
    else
    {
        PLOUTUS_LOGD("{} [signal] pricer_type {}", LOG_, stat_.pricer_type);
    }
    return NAN;
}

double regression_t::get_neg_signal()
{
    if (stat_.pricer_type == regression_stat_t::NEXT_TICK_TOP)
    {
        return param_.data.top.neg_signal;
    }
    else if (stat_.pricer_type == regression_stat_t::VOLUME_BAR)
    {
        return param_.data.volume_bar.neg_signal;
    }
    else if (stat_.pricer_type == regression_stat_t::VOLUME_REVERSE)
    {
        return param_.data.volume_reverse.neg_signal;
    }
    else
    {
        PLOUTUS_LOGD("{} [signal] pricer_type {}", LOG_, stat_.pricer_type);
    }
    return NAN;
}
