/*
 * 2026 Hvate
 * All rights reserved.
 *
 * FAST 模式（EARLY_NEXT_TICK_MR，fast_mode_t）— late_exec 延迟后 IOC 吃单。
 *
 * 链路：PUB_MKT → fast_md_logic → 在 executor_ 上登记 late_exec 后到期的定时任务
 *   → fast_trading_logic → place_limit_order(IOC) / smart_market_order。
 * 与 TAKE 共用 take_param（init 继承 take_mode_t）；bigsig 强制 cover/sell 时走 market。
 *
 * 线程：fast_trading_logic 跑在 executor_ 的工作线程上，不拿策略锁；只读 fast_tradable_，
 * 经 snapshot_mutex_ 取信号、bigsig、盘口快照（快照由 after_update 在策略线程里刷新）。
 * executor_ 在 shutdown / 析构时 join，进程退出前不会有延迟单还在跑。
 */

#include "pricer_modes.h"
#include "../utils.h"
#include "../regression_t.h"

#include <chrono>

using namespace ploutus::pricer::strategy;
using ploutus::time::nano_to_string;
using ploutus::protobuf::place_order_t;

namespace
{
    /** 与 get_mid_px 相同的规则，作用在快照上：双边有效取中间价，否则取单边，均无效为 NAN。 */
    template <typename quote_t>
    double fast_mid_px(const quote_t& quote)
    {
        const bool bid_ok = quote.bid_px > 0 && quote.bid_vol > 0;
        const bool ask_ok = quote.ask_px > 0 && quote.ask_vol > 0;
        if (bid_ok && ask_ok)
        {
            return (quote.bid_px + quote.ask_px) / 2;
        }

        if (bid_ok)
        {
            return quote.bid_px;
        }

        if (ask_ok)
        {
            return quote.ask_px;
        }
        return NAN;
    }
} // namespace

void fast_mode_t::init(const std::string& strategy_name)
{
    take_mode_t::init(strategy_name);
    executor_.start(nullptr);
}

void fast_mode_t::shutdown()
{
    fast_tradable_ = false;
    executor_.stop();
}

/** PUB_MKT：校验通过后在 executor_ 上登记延迟单（不阻塞 md 线程）。 */
void fast_mode_t::fast_md_logic()
{
    uint64_t md_time = market_data_->timestamps.exchange;
    auto position = order_handler_->get_position();
    //conditions that we don't do any trades
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}",
            tag_, market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", tag_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}", tag_, market_data_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }

    if (position.theo_position != 0)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to theo pos {} last_order_time {}", tag_, market_data_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to last_order_time {}", tag_, market_data_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }

    // theo_position / last_order_time 要等延迟单真正发出后才更新；late_exec 期间来的 tick
    // 会通过上面的检查，所以用在途标记保证同一时刻只有一笔延迟单
    bool expected = false;
    if (!fast_in_flight_.compare_exchange_strong(expected, true))
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic: fast order in flight", tag_, market_data_->contract, nano_to_string(md_time));
        return;
    }

    // late_exec 单位纳秒；到期任务在 executor_ 线程执行，参数按登记时的值拷贝
    PLOUTUS_LOGI("{} schedule fast order md_timestamp {} late_exec_ns {}", tag_, nano_to_string(md_time), mode_param_.late_exec);
    const auto due = runtime::actor_t::clock_t::now()
        + std::chrono::nanoseconds(static_cast<std::chrono::nanoseconds::rep>(mode_param_.late_exec));
    executor_.schedule("fast_order", due, [this, tag = tag_, stat = stat_, symbol = symbol_, param = mode_param_, md_time]
    {
        fast_trading_logic(this, tag, stat, symbol, param, md_time);
    });
}

/**
 * 延迟单（executor_ 线程，late_exec 到期后）：按 tgt_px±take/low_take 算 IOC 限价；
 * bigsig 方向过滤开仓；force_cover/force_sell 时平仓走 market。
 */
void fast_mode_t::fast_trading_logic(fast_mode_t* mode, std::string tag_, regression_stat_t stat_, symbol_info_t symbol_, take_param_t param, uint64_t md_time)
{
    struct in_flight_guard_t
    {
        std::atomic<bool>& flag;
        ~in_flight_guard_t() { flag = false; }
    } in_flight_guard{ mode->fast_in_flight_ };

    // late_exec 期间策略可能已 stop/freeze/关停、出了交易时段或触及涨跌停预警，此时放弃本次发单
    if (!mode->fast_tradable_)
    {
        PLOUTUS_LOGI("{} skip fast order after late_exec: strategy not tradable md_timestamp {}", tag_, nano_to_string(md_time));
        return;
    }

    signal_stat_t signal_snapshot;
    bigsig_stat_t bigsig_snapshot;
    fast_quote_t quote;
    {
        std::lock_guard<std::mutex> lock(mode->snapshot_mutex_);
        signal_snapshot = mode->param_.signal_param.last_signal;
        bigsig_snapshot = mode->param_.bigsig_param.bigsig;
        quote = mode->fast_quote_;
    }
    const signal_stat_t* signal = &signal_snapshot;
    const bigsig_stat_t* bigsig = &bigsig_snapshot;

    PLOUTUS_LOGI("{} after late_exec md_timestamps{} signal_timestamps {} sig_val {}", tag_, nano_to_string(md_time), nano_to_string(signal->lastupdate), signal->signal_value);

    if (std::isnan(signal->signal_value))
    {
        return;
    }

    int max_size = stat_.size;
    auto curr_pos = mode->order_handler_->get_position().current_position;
    const double mid_px = fast_mid_px(quote);
    if (std::isnan(mid_px))
    {
        PLOUTUS_LOGW("{} skip fast order: no valid quote md_timestamp {}", tag_, nano_to_string(md_time));
        return;
    }
    double tgt_px = mid_px + signal->signal_value * symbol_.ticksize;

    double buy_px   = floor((tgt_px - param.take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double short_px = ceil((tgt_px  + param.take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double cover_px = floor((tgt_px - param.low_take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double sell_px  = ceil((tgt_px  + param.low_take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;

    bool allow_buy   = (curr_pos <  max_size && bigsig->bigsig_value >= 0);
    bool allow_short = (curr_pos > -max_size && bigsig->bigsig_value <= 0);
    bool allow_cover = (curr_pos < 0);
    bool allow_sell  = (curr_pos > 0);
    bool force_cover = (bigsig->bigsig_value > 0);
    bool force_sell  = (bigsig->bigsig_value < 0);

    int c_vol = -curr_pos;
    int b_vol = (curr_pos<= 0) ? max_size : max_size-curr_pos;
    int s_vol = (curr_pos>= 0) ?-max_size :-max_size-curr_pos;

    if (allow_cover)
    {
        if (force_cover)
        {
            mode->order_handler_->smart_market_order(md_time, c_vol);
        }
        else
        {
            mode->order_handler_->place_limit_order(md_time, c_vol, cover_px, place_order_t::IOC);
        }
    }
    else if (allow_sell)
    {
        if (force_sell)
        {
            mode->order_handler_->smart_market_order(md_time, c_vol);
        }
        else
        {
            mode->order_handler_->place_limit_order(md_time, c_vol, sell_px, place_order_t::IOC);
        }
    }

    if (allow_buy)
    {
        mode->order_handler_->place_limit_order(md_time, b_vol, buy_px, place_order_t::IOC);
    }

    if (allow_short)
    {
        mode->order_handler_->place_limit_order(md_time, s_vol, short_px, place_order_t::IOC);
    }

    PLOUTUS_LOGI("[regression][fast_trading_logic] px_time {} mid_px {} sig_time {} raw_val {} sig_val {} "
        "big_sig {} big_time {} tgt_px {} take {} low_take {} buy_px {} short_px {} cover_px {} "
        "sell_px {} allow_buy {} allow_short {} allow_cover {} allow_sell {} c_vol {} b_vol {} s_vol {}",
        nano_to_string(md_time), mid_px, nano_to_string(signal->lastupdate), signal->raw_value, 
        signal->signal_value, bigsig->bigsig_value, nano_to_string(bigsig->bigsig_time), tgt_px, param.take, 
        param.low_take, buy_px, short_px,cover_px, sell_px, allow_buy, allow_short, allow_cover, allow_sell, c_vol, b_vol, s_vol);
}

void fast_mode_t::on_status_changed(regression_stat_t::trading_status_t status)
{
    if (status != regression_stat_t::TRADING)
    {
        fast_tradable_ = false;
    }
}

/** 在策略线程里刷新 FAST 线程要用的快照：盘口一档 + 是否可交易。 */
void fast_mode_t::refresh_fast_snapshot()
{
    fast_tradable_ = stat_.trading_status == regression_stat_t::TRADING
        && stat_.time_status == regression_stat_t::TRADING_HOUR
        && stat_.mkt_status == regression_stat_t::NORMAL;

    if (!market_data_)
    {
        return;
    }

    // 本函数在行情回调线程里、这一笔行情写完之后调用，此时读出的一档是完整的
    fast_quote_t quote;
    quote.bid_px = market_data_->bid[0].price;
    quote.ask_px = market_data_->ask[0].price;
    quote.bid_vol = market_data_->bid[0].volume;
    quote.ask_vol = market_data_->ask[0].volume;

    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    fast_quote_ = quote;
}
