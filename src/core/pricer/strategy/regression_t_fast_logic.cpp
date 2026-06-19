/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t FAST 模式实现 — 独立线程 late_exec 延迟后 IOC 吃单。
 *
 * 链路：PUB_MKT → fast_md_logic → detach fast_trading_logic 线程
 *   → nanosleep(late_exec) → place_limit_order(IOC) / smart_market_order。
 * 与 TAKE 共用 take_param；bigsig 强制 cover/sell 时走 market。
 */

#include "utils.h"
#include "regression_t.h"


using namespace ploutus::pricer::strategy;
using ploutus::time::nano_to_string;
using ploutus::protobuf::place_order_t;

/** PUB_MKT：校验通过后 detach 异步 fast_trading_logic（不阻塞 md 线程）。 */
void regression_t::fast_md_logic()
{
    auto position = order_handler_->get_position();
    uint64_t md_time = md_->timestamps.exchange;
    //conditions that we don't do any trades
    if (stat_.trading_status != regression_stat_t::TRADING || stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} "
                          "skip trade logic trade {} mkt {} time {}",
                          LOG_, md_->contract, nano_to_string(md_time),
                          int(stat_.trading_status),
                          int(stat_.mkt_status),
                          int(stat_.time_status));

        if (stat_.trading_status == regression_stat_t::STOPPED && position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGW("{} unsubscribe all timestamp {}", LOG_, nano_to_string(md_time));
            unsubscribe_all(shared_from_this());
        }

        if (position.current_position != 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGD("{} contract {} timestamp {} close all position curr {} theo {}", LOG_, md_->contract, nano_to_string(md_time), position.current_position, position.theo_position);
            close_all_position();
        }
        return;
    }

    if (position.theo_position != 0)
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to theo pos {} last_order_time {}", LOG_, md_->contract, nano_to_string(md_time), position.theo_position, nano_to_string(order_handler_->get_last_order_time()));
        return;
    }
    if (exch_time_ <= order_handler_->get_last_order_time())
    {
        PLOUTUS_LOGE("{} contract {} timestamp {} skip trade logic due to last_order_time {} ", LOG_, md_->contract, nano_to_string(md_time), nano_to_string(order_handler_->get_last_order_time()));
        return;
    }
    std::thread (fast_trading_logic, LOG_, stat_, symbol_, param_.data.take, &param_.signal_param.last_signal, &param_.bigsig_param.bigsig, md_, shared_from_this()).detach();
    return;
}

/**
 * 异步交易线程：late_exec 纳秒 sleep 后按 tgt_px±take/low_take 算 IOC 限价；
 * bigsig 方向过滤开仓；force_cover/force_sell 时平仓走 market。
 */
void regression_t::fast_trading_logic(std::string LOG_, regression_stat_t stat_, symbol_info_t symbol_, take_param_t param, signal_stat_t* signal, bigsig_stat_t* bigsig, ploutus::signal::market_data_t* md_, std::shared_ptr<regression_t> strategy)
{
    uint64_t md_time = uint64_t(md_->timestamps.exchange);
    PLOUTUS_LOGI("{} before sleep md_timestamp {} signal_lastupdate {} signal_value {}", LOG_, nano_to_string(md_time), nano_to_string(signal->lastupdate), signal->signal_value);

    struct timespec tim, tim2;
    tim.tv_sec = 0;
    tim.tv_nsec = param.late_exec;
    if (nanosleep(&tim, &tim2) < 0)
    {
        PLOUTUS_LOGE("{} nano sleep system call failed \n");
        return;
    }
    PLOUTUS_LOGI("{} after sleep md_timestamps{} signal_timestamps {} sig_val {}", LOG_, nano_to_string(md_time), nano_to_string(signal->lastupdate), signal->signal_value);

    if (std::isnan(signal->signal_value))
    {
        return;
    }

    int max_size = stat_.size;
    auto curr_pos = strategy->order_handler_->get_position().current_position;
    double tgt_px = get_mid_px(md_) + signal->signal_value * symbol_.ticksize;

    double buy_px   = floor((tgt_px - param.take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double short_px = ceil((tgt_px  + param.take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double cover_px = floor((tgt_px - param.low_take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;
    double sell_px  = ceil((tgt_px  + param.low_take*symbol_.ticksize)/symbol_.ticksize)*symbol_.ticksize;

    bool allow_buy   = (curr_pos < max_size && bigsig->bigsig_value >= 0);
    bool allow_short = (curr_pos >-max_size && bigsig->bigsig_value <= 0);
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
            strategy->order_handler_->smart_market_order(md_time, c_vol);
        }
        else
        {
            strategy->order_handler_->place_limit_order(md_time, c_vol, cover_px, place_order_t::IOC);
        }
    }
    else if (allow_sell)
    {
        if (force_sell)
        {
            strategy->order_handler_->smart_market_order(md_time, c_vol);
        }
        else
        {
            strategy->order_handler_->place_limit_order(md_time, c_vol, sell_px, place_order_t::IOC);
        }
    }

    if (allow_buy)
    {
        strategy->order_handler_->place_limit_order(md_time, b_vol, buy_px, place_order_t::IOC);
    }

    if (allow_short)
    {
        strategy->order_handler_->place_limit_order(md_time, s_vol, short_px, place_order_t::IOC);
    }

    PLOUTUS_LOGI("[fast_trading_logic] px_time {} mid_px {} "
                   "sig_time {} raw_val {} sig_val {} big_sig {} big_time {} "
                   "tgt_px {} take {} low_take {} "
                   "buy_px {} short_px {} cover_px {} sell_px {} "
                   "allow_buy {} allow_short {} allow_cover {} allow_sell {} "
                   "c_vol {} b_vol {} s_vol {}",
                   nano_to_string(md_time), get_mid_px(md_),
                   nano_to_string(signal->lastupdate), signal->raw_value, signal->signal_value,
                   bigsig->bigsig_value, nano_to_string(bigsig->bigsig_time),
                   tgt_px, param.take, param.low_take,
                   buy_px, short_px,cover_px, sell_px,
                   allow_buy, allow_short, allow_cover, allow_sell,
                   c_vol, b_vol, s_vol);
}

void regression_t::fast_result_logic(int64_t filled_volume, double filled_price)
{
    update_trading_status();
}

void regression_t::fast_signal_logic()
{
}
