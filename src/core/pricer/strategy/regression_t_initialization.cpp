/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_t 策略初始化 — 从 strategy_info.conf 解析配置并注册行情/信号订阅。
 *
 * 在整条 Pricer 链路中的位置：
 *   core_t / bridge → regression_t::new_strategy()
 *   → 本文件 regression_t::init()（读 conf、设 stat_/param_、发订阅）
 *   → setup_order_chain() → recv() 消费 MKT_DATA / PUB_SIG 等消息。
 *
 * 配置关联（strategy_info.conf，示例 regression.smoke）：
 *   - pricer_type：决定建哪个 pricer_mode_t 子类（modes/），由它设 stat_.use_signal / use_bigsig / use_losswin 及 param_
 *   - trade_symbol, size, max_loss, unrealized_max_loss, freeze_seconds
 *   - take / stop_loss / take_profit（SWING）、model_type, signal_time, signals{名:系数}
 *   - big_sig_type, big_sig_pos, big_sig_neg, signal_sample_size, big_sig_valid_check
 *   - stime, etime, trading_hours, force_flat_seconds, force_flat_times
 *   - exec_mode, soft_alert, hard_alert, has_max_min
 *   各 pricer 子类型另有 bar_size、take 等字段，见 modes/<模式>_mode_t.cpp 的 init_*_param。
 *
 * 订阅副作用：init_trade_symbol → SUB_SYM；init_signal → SUB_SIG（经 signal_server / ss_t）。
 * 详见 regression_t.h、subscriber_t.cpp、src/examples/cpp/fixtures/model_dumper/strategy_info.conf。
 */

#include "regression_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

#include <array>
#include <utility>
#include <optional>
#include <stdexcept>

using namespace ploutus::pricer::strategy;
using ploutus::time::trading_hours_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::strategy_parser_t;

namespace
{
    template <typename value_t, std::size_t size>
    using name_table_t = std::array<std::pair<const char*, value_t>, size>;

    // strategy_info.conf 的 pricer_type 名字 → 枚举
    const name_table_t<regression_stat_t::pricer_type_t, 13> k_pricer_types{{
        {"SAME_TICK_PATS",       regression_stat_t::SAME_TICK_PATS},
        {"SAME_TICK_TAKER",      regression_stat_t::SAME_TICK_TAKER},
        {"NEXT_TICK_MR",         regression_stat_t::NEXT_TICK_MR},
        {"NEXT_TICK_MR_BIG_SIG", regression_stat_t::NEXT_TICK_MR_BIG_SIG},
        {"NEXT_TICK_SWING",      regression_stat_t::NEXT_TICK_SWING},
        {"EARLY_NEXT_TICK_MR",   regression_stat_t::EARLY_NEXT_TICK_MR},
        {"NEXT_TICK_TOP",        regression_stat_t::NEXT_TICK_TOP},
        {"BAR_TOP",              regression_stat_t::BAR_TOP},
        {"DAILY_PLAIN",          regression_stat_t::DAILY_PLAIN},
        {"BAR_INTERVAL",         regression_stat_t::BAR_INTERVAL},
        {"VOLUME_REVERSE",       regression_stat_t::VOLUME_REVERSE},
        {"VOLUME_BAR",           regression_stat_t::VOLUME_BAR},
        {"INTRADAY_VOLUME",      regression_stat_t::INTRADAY_VOLUME},
    }};

    // strategy_info.conf 的 exec_mode 名字 → 枚举
    const name_table_t<regression_stat_t::exec_mode_t, 4> k_exec_modes{{
        {"LIMIT",     regression_stat_t::LIMIT},
        {"AG_LIMIT",  regression_stat_t::AG_LIMIT},
        {"MARKET",    regression_stat_t::MARKET},
        {"GFD_LIMIT", regression_stat_t::GFD_LIMIT},
    }};

    template <typename value_t, std::size_t size>
    std::optional<value_t> find_by_name(const name_table_t<value_t, size>& table, const std::string& name)
    {
        for (const auto& entry : table)
        {
            if (name == entry.first) return entry.second;
        }
        return std::nullopt;
    }
} // namespace

// 解析交易合约元数据并订阅该 symbol 的行情。
//
// 读取 strategy_info.conf：trade_symbol, soft_alert, hard_alert, has_max_min（可选）。
// soft/hard_alert 为 tick 倍数，乘 ticksize 后写入 symbol 告警阈值。
// 副作用：subscribe_symbol → signal_server 发送 msg_t::SUB_SYM，Ss 后续推送 MKT_DATA 至 recv()。
void regression_t::init_trade_symbol(const std::string& strategy, symbol_info_t& symbol)
{
    std::string s = strategy_parser_t::get_string_param(strategy, "trade_symbol");
    symbol.symbol = s;
    symbol.contract = symbol_parser_t::get_contract(s);
    symbol.ticksize = symbol_parser_t::get_ticksize(s);
    symbol.max_price = symbol_parser_t::get_max_price(s);
    symbol.min_price = symbol_parser_t::get_min_price(s);
    symbol.multiplier = symbol_parser_t::get_multiplier(s);
    symbol.max_min_ready = strategy_parser_t::has_param(strategy, "has_max_min");
    symbol.soft_alert = strategy_parser_t::get_double_param(strategy, "soft_alert") * symbol.ticksize;
    symbol.hard_alert = strategy_parser_t::get_double_param(strategy, "hard_alert") * symbol.ticksize;
    
    //调用: subscriber_t::subscribe_symbol
    subscribe_symbol(symbol_.symbol, feed_receptor());
}

// 将 conf 中的止损额度换算为货币单位（tick × multiplier × size）。
//
// 必填：max_loss, unrealized_max_loss（单位：tick 数，与 regression.smoke 一致）。
// 副作用：仅写入 risk_param_t，无订阅；运行时由各交易逻辑读取。
void regression_t::init_risk(const std::string& strategy, risk_param_t& param, const symbol_info_t& symbol, const uint64_t size)
{
    strategy_parser_t::require_param(strategy, "max_loss");
    strategy_parser_t::require_param(strategy, "unrealized_max_loss");
    param.max_loss = strategy_parser_t::get_double_param(strategy, "max_loss") * symbol.ticksize * symbol.multiplier * size;
    param.unrealized_max_loss = strategy_parser_t::get_double_param(stat_.strategy_name, "unrealized_max_loss") * symbol.ticksize * symbol.multiplier * size;
}

// 初始化大单信号（bigsig）阈值参数，供 use_bigsig 的 pricer 在开盘样本上估计或直接使用固定阈值。
//
// big_sig_type 分支：
//   - fixed：big_sig_pos/neg 为绝对阈值，is_ready=true，不需开盘估计；
//   - max_open：pos/neg 为乘数，开盘前 signal_sample_size 个 tick 内取极值再乘系数得阈值。
// 可选 big_sig_valid_check：连续有效 tick 数，0 表示不校验。
// 副作用：重置 bigsig 运行时 stat 为未触发；无 SUB 消息。
void regression_t::init_bigsig_param(const std::string& strategy, bigsig_param_t& param)
{
    strategy_parser_t::require_param(strategy, "big_sig_pos");
    strategy_parser_t::require_param(strategy, "big_sig_neg");
    strategy_parser_t::require_param(strategy, "big_sig_type");

    if (strategy_parser_t::get_string_param(strategy, "big_sig_type") == "fixed")
    {
        param.is_ready = true;
        param.is_fixed_thr = true;
        param.pos_thr = strategy_parser_t::get_double_param(strategy, "big_sig_pos");
        param.neg_thr = strategy_parser_t::get_double_param(strategy, "big_sig_neg");
        param.pos_mult = NAN;
        param.neg_mult = NAN;
    }
    else if (strategy_parser_t::get_string_param(strategy, "big_sig_type") == "max_open")
    {
        // max_open：开盘窗口内用样本极值 × big_sig_pos/neg（取 abs）估计动态阈值
        param.is_ready = false;
        param.is_fixed_thr = false;
        param.pos_thr = NAN;
        param.neg_thr = NAN;
        param.pos_mult = std::abs(strategy_parser_t::get_double_param(strategy, "big_sig_pos"));
        param.neg_mult = std::abs(strategy_parser_t::get_double_param(strategy, "big_sig_neg"));
        param.sample_size = strategy_parser_t::get_uint64_param(strategy, "signal_sample_size");
    }
    else
    {
        PLOUTUS_UNREACHABLE("regression_t::init_bigsig_param: unknown big_sig_type for strategy {}", strategy);
    }

    if (strategy_parser_t::has_param(strategy, "big_sig_valid_check"))
    {
        param.valid_check = strategy_parser_t::get_uint64_param(strategy, "big_sig_valid_check");
    }
    else
    {
        param.valid_check = 0L;
    }
    // 运行时 bigsig_stat：md_time, bigsig_time, bigsig_value, bigsig_px, valid
    param.bigsig = {0L, 0L, NAN, NAN, false};
}

// 信号模型与时间戳语义，不发起订阅（订阅在 init_signal）。
//
// model_type：delta 时 is_delta_model=true，加权合成用差分而非绝对值。
// signal_time 可选，默认 exchange；非 exchange 时用本地时间戳字段。
// 初始化 last_signal / cmpl_signal 为空，等待 PUB_SIG 填充。
void regression_t::init_signal_param(const std::string& strategy, signal_param_t& param)
{
    strategy_parser_t::require_param(strategy, "model_type");
    std::string model_type = strategy_parser_t::get_string_param(strategy, "model_type");
    param.is_delta_model = (model_type == "delta");
    param.use_exch_time = true;

    if (strategy_parser_t::has_param(strategy, "signal_time"))
    {
        std::string signal_time = strategy_parser_t::get_string_param(strategy, "signal_time");
        param.use_exch_time = (signal_time == "exchange");
    }
    // 字段依次为：lastupdate、md_time、local_time、signal_value、raw_value、mid_px
    param.last_signal = {0L, 0L, 0L, NAN, NAN, NAN};
    param.cmpl_signal = {0L, 0L, 0L, NAN, NAN, NAN};
}

// 解析 signals 映射（因子名 → 回归系数），并向 Ss 订阅每个因子及 port/dep 关联名。
//
// 读取 signals{...}；stat_.signal_ready 初始为待就绪因子个数，recv ACK_SIG 时递减。
// 副作用：每条 subscribe_signal → msg_t::SUB_SIG；Ss 确认后推送 PUB_SIG。
// port/dep 来自 signals.conf 命名，去重记入日志 related size，便于排查级联订阅。
void regression_t::init_signal(const std::string& strategy)
{
    strategy_parser_t::require_param(strategy, "signals");
    sig2coeff_ = strategy_parser_t::get_map_param(strategy, "signals");

    std::vector<std::string> related;
    stat_.signal_ready = sig2coeff_.size();

    for (auto it : sig2coeff_)
    {
        subscribe_signal(it.first, feed_receptor());
        if (signal_parser_t::has_port(it.first))
        {
            if (std::find(related.begin(), related.end(), signal_parser_t::get_port(it.first)) == related.end())
            {
                related.push_back(signal_parser_t::get_port(it.first));
            }
        }

        if (signal_parser_t::has_dep(it.first))
        {
            if (std::find(related.begin(), related.end(), signal_parser_t::get_dep(it.first)) == related.end())
            {
                related.push_back(signal_parser_t::get_dep(it.first));
            }
        }
    }

    PLOUTUS_LOGI("{} {} signals has been be subscribed related size {}", tag_, sig2coeff_.size(), related.size());
}

// 从 conf 构建 trading_hours_t：有效交易段、日切 stime/etime、可选强平窗口。
//
// 必填：stime, etime, trading_hours（如 ["09:00-10:15", ...]）。
// force_flat_seconds 缺省：仅 set_trading_hours(hours, stime, etime)。
// 有 force_flat_seconds 无 force_flat_times：各收盘前 force_flat_seconds 秒强平；
// 两者皆有：仅在 force_flat_times 指定时刻前 force_flat_seconds 秒强平。
static inline void init_trading_hours(const std::string& strategy, trading_hours_t& trading_hours)
{
    strategy_parser_t::require_param(strategy, "stime");
    strategy_parser_t::require_param(strategy, "etime");
    strategy_parser_t::require_param(strategy, "trading_hours");
    std::string stime = strategy_parser_t::get_string_param(strategy, "stime");
    std::string etime = strategy_parser_t::get_string_param(strategy, "etime");
    std::vector<std::string> hours = strategy_parser_t::get_str_vec_param(strategy, "trading_hours");

    if (!strategy_parser_t::has_param(strategy, "force_flat_seconds"))
    {
        trading_hours.set_trading_hours(hours, stime, etime);
        return;
    }

    uint64_t force_flat_seconds = strategy_parser_t::get_uint64_param(strategy, "force_flat_seconds");
    if (!strategy_parser_t::has_param(strategy, "force_flat_times"))
    {
        trading_hours.set_trading_hours(hours, stime, etime, force_flat_seconds);
    }
    else
    {
        std::vector<std::string> force_flat_times = strategy_parser_t::get_str_vec_param(strategy, "force_flat_times");
        trading_hours.set_trading_hours(hours, stime, etime, force_flat_times, force_flat_seconds);
    }
}

// 策略总初始化：由 new_strategy() 在构造后立即调用。
//
// 顺序概要：stat_ 默认值 → 按 pricer_type 建 mode_，由它设 use_* 与本模式 param → 合约/风控/冻结
// → 条件 init_signal* / init_bigsig → 交易时段 → exec_mode → show_status。
// init_trade_symbol 会改 trading_status，故 stat_.trading_status=INIT 须在其之前设置。
void regression_t::init(const std::string& strategy_name, const std::string& tradingday)
{
    PLOUTUS_LOGI("[regression][strategy] Initializing strategy {}", strategy_name);
    stat_.count = 0L;
    stat_.tradingday = tradingday;
    stat_.strategy_name = strategy_name;
    tag_ = "[regression:" + strategy_name + "]";

    // 须在 init_trade_symbol 之前：后者可能更新 trading_status
    stat_.market_ready = false;
    stat_.trading_status = regression_stat_t::INIT;
    stat_.time_status = regression_stat_t::BEFORE_OPEN;
    stat_.mkt_status = strategy_parser_t::has_param(strategy_name, "has_max_min") ? regression_stat_t::NORMAL : regression_stat_t::NO_MAX_MIN;

    strategy_parser_t::require_param(strategy_name, "pricer_type");
    std::string pricer_type = strategy_parser_t::get_string_param(strategy_name, "pricer_type");

    stat_.use_losswin = false;

    const auto pricer = find_by_name(k_pricer_types, pricer_type);
    if (!pricer)
    {
        // 没有模式就没有交易逻辑，继续运行只会收行情不下单；直接让 new_strategy 失败
        PLOUTUS_LOGE("{} UNKNOWN pricer type {}", tag_, pricer_type);
        throw std::runtime_error("regression_t: unknown pricer_type " + pricer_type + " for strategy " + strategy_name);
    }
    stat_.pricer_type = *pricer;
    // 本模式的参数段与 use_signal / use_bigsig / use_losswin 由模式自己读、自己设（modes/）
    mode_ = pricer_mode_t::create(*pricer, *this);
    mode_->init(strategy_name);

    setup_order_chain();
    init_trade_symbol(strategy_name, symbol_);
    stat_.size = strategy_parser_t::get_uint64_param(strategy_name, "size");

    init_risk(strategy_name, risk_, symbol_, stat_.size);
    strategy_parser_t::require_param(strategy_name, "freeze_seconds");

    stat_.resume_time = 0L;
    stat_.freeze_seconds = strategy_parser_t::get_uint64_param(strategy_name, "freeze_seconds");
    PLOUTUS_LOGI("{} resume time {}, freeze seconds {}", tag_, stat_.resume_time, stat_.freeze_seconds);
    
    if (stat_.use_signal)
    {
        init_signal_param(strategy_name, param_.signal_param);
        init_signal(strategy_name);
    }

    if (stat_.use_bigsig) init_bigsig_param(strategy_name, param_.bigsig_param);

    init_trading_hours(strategy_name, trading_hours_);
    exch_time_ = 0L;

    // 交易时段内本地收到时间 − 交易所时间超过 max_md_delay_ms 的 tick 不进交易逻辑，并记延迟统计；不配或 0 为关闭
    const uint64_t max_md_delay_ms = strategy_parser_t::has_param(strategy_name, "max_md_delay_ms") ? strategy_parser_t::get_uint64_param(strategy_name, "max_md_delay_ms") : 0;
    max_md_delay_ns_ = max_md_delay_ms * 1000000ULL;
    PLOUTUS_LOGI("{} max_md_delay_ms {}{}", tag_, max_md_delay_ms, max_md_delay_ms == 0 ? " (stale market data guard off)" : "");

    strategy_parser_t::require_param(strategy_name, "exec_mode");
    std::string exec_mode = strategy_parser_t::get_string_param(strategy_name, "exec_mode");
    if (const auto mode = find_by_name(k_exec_modes, exec_mode))
    {
        stat_.exec_mode = *mode;
    }
    else
    {
        PLOUTUS_LOGE("{} UNKNOWN exec mode {}", tag_, exec_mode);
    }
    show_status();
}
