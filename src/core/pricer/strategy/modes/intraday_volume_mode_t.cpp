/*
 * 2026 Hvate
 * All rights reserved.
 *
 * INTRADAY_VOLUME 模式（intraday_volume_mode_t）— 多 stage checkpoint 量价+持仓量触发 bracket。
 *
 * 链路：PUB_MKT → open/base_volume 校准 → check_points[stage] 到期
 *   → 量>OI 增+价变方向 → losswin place_limit_order（stops_sizes 多档）。
 * 不依赖 PUB_SIG；flat_time 后 terminate 并 STOPPED。
 */

#include "pricer_modes.h"
#include "../regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/parse_number.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

#include <stdexcept>

using namespace ploutus::pricer::strategy;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::nano_to_string;
using ploutus::utils::strategy_parser_t;

// 第一笔 tick 晚于 open_volume_time 超过这么久，算开盘后才启动
static constexpr uint64_t late_start_tolerance_ns = 60ULL * 1000000000ULL;

void intraday_volume_mode_t::init_intraday_volume_param(const std::string& strategy, intraday_volume_param_t& param)
{
    strategy_parser_t::require_param(strategy, "flat_time");
    strategy_parser_t::require_param(strategy, "terminate");
    strategy_parser_t::require_param(strategy, "stops_sizes");
    strategy_parser_t::require_param(strategy, "volume_thresholds");
    param.terminate = strategy_parser_t::get_uint64_param(strategy, "terminate");
    std::map<std::string, double> stop2size = strategy_parser_t::get_map_param(strategy, "stops_sizes");

    if (stop2size.empty() || stop2size.size() > 5)
    {
        PLOUTUS_LOGE("[regression:{}] stops_sizes must have 1..5 entries, got {}", strategy, stop2size.size());
        throw std::runtime_error("intraday_volume: stops_sizes must have 1..5 entries");
    }

    for (unsigned int i = 0; i < 5; i++)
    {
        param.size[i] = 0;
        param.stop_loss[i] = 10000;
        param.take_profit[i] = 10000;
    }

    unsigned int i = 0;
    for (auto it : stop2size)
    {
        param.take_profit[i] = 10000;
        param.stop_loss[i] = ploutus::utils::parse_double(it.first, "strategy " + strategy + " stops_sizes key");
        param.size[i] = (int64_t)(it.second);
        i += 1;
    }

    param.open_volume = 0;
    if (strategy_parser_t::has_param(strategy, "open_volume")) param.open_volume = strategy_parser_t::get_uint64_param(strategy, "open_volume");

    param.base_volume = 0;
    if (strategy_parser_t::has_param(strategy, "base_volume")) param.base_volume = strategy_parser_t::get_uint64_param(strategy, "base_volume");

    param.stage = 0;
    param.oi_open = 0L;
    param.oi_close = 0L;
    param.px_open = NAN;
    param.px_close = NAN;

    param.open_volume_time = str2nano("09:00:00");
    if (strategy_parser_t::has_param(strategy, "open_volume_time"))
    {
        param.open_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "open_volume_time"));
    }

    param.base_volume_time = str2nano("09:30:00");
    if (strategy_parser_t::has_param(strategy, "base_volume_time"))
    {
        param.base_volume_time = str2nano(strategy_parser_t::get_string_param(strategy, "base_volume_time"));
    }
    param.base_volume_done = false;

    strategy_parser_t::require_param(strategy, "checkpoints");
    std::vector<std::string> check_inputs = strategy_parser_t::get_str_vec_param(strategy, "checkpoints");
    std::map<std::string, double> volume_thresh = strategy_parser_t::get_map_param(strategy, "volume_thresholds");
    if (check_inputs.size() != 5 || volume_thresh.size() != 5)
    {
        PLOUTUS_LOGE("[regression:{}] checkpoints/volume_thresholds must each have 5 entries, got {}/{}",
            strategy, check_inputs.size(), volume_thresh.size());
        throw std::runtime_error("intraday_volume: checkpoints and volume_thresholds must each have 5 entries");
    }

    for (unsigned int i = 0; i < 5; i++)
    {
        param.check_points[i] = str2nano(check_inputs.at(i));
        param.volume_thresh[i] = volume_thresh[check_inputs.at(i)];
    }
    param.start_volume = 0;
    param.end_volume = 0;
    param.flat_time = str2nano(strategy_parser_t::get_string_param(strategy, "flat_time"));
    param.done = false;
}

// PUB_MKT：stage 状态机（0~5）；checkpoint 时比较 period 成交量、OI、价格方向，
// 满足 volume_thresh 则按 stops_sizes 多档挂 limit bracket。
void intraday_volume_mode_t::intraday_volume_md_logic()
{
    auto& param = mode_param_;
    auto position = order_handler_->get_position();
    uint64_t md_time = market_data_->timestamps.exchange;

    if (stat_.trading_status == regression_stat_t::STOPPED)
    {
        PLOUTUS_LOGI("{} md_timestamp {} STOPPED", tag_, nano_to_string(md_time));
        if (position.current_position == 0 && position.theo_position == 0)
        {
            PLOUTUS_LOGI("{} md_timestamp {} unsubscribed", tag_, nano_to_string(md_time));
            unsubscribe_all(feed_receptor());
        }
        return;
    }

    // 停止条件：
    // 1. 已进入收盘前的 CLOSE_TIME 时段（如收盘前 10 秒）
    // 2. 在交易时段内且已过 param.flat_time（如 15:00）；限定交易时段是因为可能收到前一晚的夜盘行情
    if ((stat_.time_status == regression_stat_t::TRADING_HOUR && nano_in_day(md_time) >= nano_in_day(param.flat_time)) || stat_.time_status == regression_stat_t::CLOSE_TIME)
    {
        losswin_handler_->terminate(param.terminate);
        PLOUTUS_LOGW("{} STOPPED", tag_);
        stat_.trading_status = regression_stat_t::STOPPED;
        return;
    }

    // 不满足交易条件（交易状态、时段、行情状态）时不做交易
    if (stat_.time_status != regression_stat_t::TRADING_HOUR || stat_.mkt_status != regression_stat_t::NORMAL)
    {
        PLOUTUS_LOGD("{} contract {} timestamp {} skip trade logic trade {} mkt {} time {}", tag_, market_data_->contract, nano_to_string(md_time), int(stat_.trading_status), int(stat_.mkt_status), int(stat_.time_status));
        return;
    }

    if (nano_in_day(md_time) >= nano_in_day(param.open_volume_time) && param.open_volume == 0)
    {
        param.open_volume = market_data_->volume;
        PLOUTUS_LOGW("{} contract {} timestamp {} initialize open_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.open_volume);

        // 开盘后才启动：open_volume 取成了启动时的累计量，base_volume 量不全。
        // 配了 base_volume 就用配置值；没配就本时段不交易，免得 base_volume 偏小（甚至为 0）让成交量条件一直成立
        if (nano_in_day(md_time) > nano_in_day(param.open_volume_time) + late_start_tolerance_ns)
        {
            param.base_volume_done = true;
            if (param.base_volume > 0)
            {
                PLOUTUS_LOGW("{} contract {} timestamp {} started after open_volume_time, use configured base_volume {}",
                    tag_, market_data_->contract, nano_to_string(md_time), param.base_volume);
            }
            else
            {
                param.done = true;
                PLOUTUS_LOGE("{} contract {} timestamp {} started after open_volume_time {} without configured base_volume, no trading this session",
                    tag_, market_data_->contract, nano_to_string(md_time), nano_to_string(param.open_volume_time));
            }
        }
        return;
    }

    if (!param.base_volume_done && nano_in_day(md_time) <= nano_in_day(param.base_volume_time))
    {
        param.base_volume = market_data_->volume - param.open_volume;
        return;
    }
    else if (!param.base_volume_done)
    {
        PLOUTUS_LOGW("{} contract {} timestamp {} base_volume {}", tag_, market_data_->contract, nano_to_string(md_time), param.base_volume);
        param.base_volume_done = true;
        if (param.base_volume == 0)
        {
            param.done = true;
            PLOUTUS_LOGE("{} contract {} timestamp {} base_volume is 0, no trading this session", tag_, market_data_->contract, nano_to_string(md_time));
        }
        return;
    }

    if (param.stage >= 5) return;
    
    // base_volume 已取好，下面按检查点交易
    bool checkpoint = false;
    if (nano_in_day(md_time) >= nano_in_day(param.check_points[param.stage]) && !param.done)
    {
        param.stage += 1;
        checkpoint = true;
    }

    if (param.stage == 0 || param.stage > 5 || param.done) return;

    if (!checkpoint)
    {
        param.px_close = market_data_->lastprice;
        param.oi_close = market_data_->openinterest;
        param.end_volume = market_data_->volume;
        return;
    }

    // 到了检查点时刻：执行检查点逻辑
    if (nano_in_day(md_time) == nano_in_day(param.check_points[param.stage-1]))
    {
        param.px_close   = market_data_->lastprice;
        param.oi_close   = market_data_->openinterest;
        param.end_volume = market_data_->volume;
    }
    PLOUTUS_LOGW("{} contract {} timestamp {} pxoi {}/{} {}/{} current_volume {} base_volume {} thresh {}",
        tag_, market_data_->contract, nano_to_string(md_time), 
        param.px_open, param.px_close, param.oi_open, param.oi_close,
        param.end_volume-param.start_volume,
        param.base_volume,
        param.volume_thresh[param.stage-1]);

    if (param.stage > 1 && param.end_volume - param.start_volume > param.volume_thresh[param.stage-1] * param.base_volume && param.oi_close > param.oi_open && param.px_close != param.px_open)
    {
        double  bid     = market_data_->bid[0].price;
        double  ask     = market_data_->ask[0].price;
        int64_t bid_qty = market_data_->bid[0].volume;
        int64_t ask_qty = market_data_->ask[0].volume;
        PLOUTUS_LOGW("{}[intraday_volume] {} exch_time {} current_volume {} start_volume {} volume_thresh {} base_volume {} pxoi {}/{} {}/{}",
            tag_, symbol_.contract, nano_to_string(md_time),
            market_data_->volume, param.start_volume,
            param.volume_thresh[param.stage-1], param.base_volume,
            param.px_open, param.px_close, param.oi_open, param.oi_close);
            
        for (unsigned i = 0; i < 5; i++)
        {
            if (param.size[i] == 0) continue;

            int64_t target_qty = (param.px_close > param.px_open ? param.size[i] : -param.size[i]);
            double target_px   = (target_qty > 0 ? bid : ask);
            double profit_px   = (target_qty > 0 ? std::min(symbol_.max_price, target_px+symbol_.ticksize * param.take_profit[i]) 
                : std::max(symbol_.min_price, target_px-symbol_.ticksize * param.take_profit[i]));
            double loss_px     = (target_qty > 0 ? std::max(symbol_.min_price, target_px-symbol_.ticksize * param.stop_loss[i]) 
                : std::min(symbol_.max_price, target_px+symbol_.ticksize * param.stop_loss[i]));

            PLOUTUS_LOGW("{}[intraday_volume] {} exch_time {} bid {}@{} ask {}@{} {} SIGNAL {}@{} profit_px {} loss_px {}",
                tag_, symbol_.contract, nano_to_string(md_time), bid_qty, bid, ask_qty, ask,
                (target_qty == 0 ? "NO" : (target_qty > 0) ? "LONG" : "SHORT"), target_qty, target_px, profit_px, loss_px);
                
            uint64_t order_id = losswin_handler_->place_limit_order(md_time, target_qty, target_px, profit_px, loss_px);
            losswin_order_id_.push_back(order_id);
        }
        param.done = true;
    }

    // 为下一个检查点重新取起点：成交量、开盘价、持仓量
    param.start_volume = market_data_->volume;
    param.px_open      = market_data_->lastprice;
    param.oi_open      = market_data_->openinterest;
    param.oi_close     = market_data_->openinterest;
    param.px_close     = market_data_->lastprice;
    param.end_volume   = market_data_->volume;
}

void intraday_volume_mode_t::print_param(const intraday_volume_param_t& param)
{
    PLOUTUS_LOGI("{}[intraday_volume_param] open_volume_time {} open_volume {} "
        "base_volume_time {} base_volume {} stop_loss {} {} {} {} {} take_profit {} {} "
        "{} {} {} size {} {} {} {} {} check_points {} {} {} {} {} volume_thresh {} {} {} {} {} terminate {}",
        tag_, nano_to_string(param.open_volume_time), param.open_volume,
        nano_to_string(param.base_volume_time), param.base_volume, param.stop_loss[0],
        param.stop_loss[1], param.stop_loss[2], param.stop_loss[3], param.stop_loss[4],
        param.take_profit[0], param.take_profit[1], param.take_profit[2], param.take_profit[3],
        param.take_profit[4], param.size[0], param.size[1], param.size[2], param.size[3], param.size[4],
        nano_to_string(param.check_points[0]), nano_to_string(param.check_points[1]), nano_to_string(param.check_points[2]),
        nano_to_string(param.check_points[3]), nano_to_string(param.check_points[4]), param.volume_thresh[0], param.volume_thresh[1],
        param.volume_thresh[2], param.volume_thresh[3], param.volume_thresh[4], param.terminate);
}

void intraday_volume_mode_t::init(const std::string& strategy_name)
{
    // 不用 signal / bigsig，走 losswin；不等待因子 ACK
    stat_.use_signal = false;
    stat_.use_bigsig = false;
    stat_.use_losswin = true;
    stat_.signal_ready = 0;
    init_intraday_volume_param(strategy_name, mode_param_);
}

void intraday_volume_mode_t::show_param()
{
    print_param(mode_param_);
}
