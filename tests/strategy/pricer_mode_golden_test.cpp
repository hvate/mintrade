/*
 * 2026 Hvate
 * All rights reserved.
 *
 * 各 pricer_type 的行为金标准（characterization test）。
 *
 * 同一串确定性的行情 / 因子，经 fake td 闭环成交（IOC 立即成交、GFD 价格穿过时成交、撤单立即确认），
 * 记录每个模式发出的全部委托、撤单与状态变化，和 tests/strategy/golden/<模式>.txt 逐行比对。
 * 用来保证重构（如 regression_t 按 pricer 类型拆分）不改变任何模式的交易行为。
 *
 * 行为有意改变时重新生成：PLOUTUS_UPDATE_GOLDEN=1 ./ut "[golden]"，检查 diff 后再提交。
 * 看某个模式为什么不下单：PLOUTUS_GOLDEN_VERBOSE=1 ./ut "[golden]" -c top（打开 DEBUG 日志到标准输出）。
 * EARLY_NEXT_TICK_MR（FAST）在后台线程延时下单，时序不确定，不进金标准，由 [fast] 用例覆盖。
 */

#include "td_fake.h"
#include "config_fake.h"
#include "regression_fixture.h"

#include <pricer/strategy/regression_t.h>
#include <ploutus/log/logger_t.h>
#include <protobuf/order_t.pb.h>

#include <catch.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace ploutus::protobuf;
using ploutus::pricer::strategy::regression_t;
using regression_test::regression_ss_fake_t;
using regression_test::session_exchange_ns;

namespace
{
    const char* k_strategies = R"(
    {
        "golden.mr": {
            "pricer_type": "NEXT_TICK_MR", "take": 0.8, "low_take": 0.4
        },
        "golden.mr_big": {
            "pricer_type": "NEXT_TICK_MR_BIG_SIG", "take": 0.8, "low_take": 0.4
        },
        "golden.same_tick": {
            "pricer_type": "SAME_TICK_TAKER", "take": 0.8, "low_take": 0.4
        },
        "golden.pats": {
            "pricer_type": "SAME_TICK_PATS", "take": 0.8, "low_take": 0.4
        },
        "golden.swing": {
            "pricer_type": "NEXT_TICK_SWING", "take": -1, "stop_loss": 3, "take_profit": 5
        },
        "golden.bar_interval": {
            "pricer_type": "BAR_INTERVAL", "take": 0.8, "standardized": "true",
            "adjust": [0, 1], "stop_loss": 5, "take_profit": 10, "top_size": 3,
            "checkpoints": ["09:30:15", "09:45:00", "10:00:00", "13:45:00"], "flat_time": "14:55:00"
        },
        "golden.top": {
            "pricer_type": "NEXT_TICK_TOP", "take": 0.01, "trade_logic": "top|std|sum", "px_move": "false",
            "adjust": [0, 1, -1], "stop_loss": 5, "take_profit": 10, "top_size": 3,
            "sample_stime": "09:30:00", "sample_etime": "09:40:00", "flat_time": "14:55:00",
            "check_points_flatten": ["10:00:00"], "volume_reverse_ratio": 0.5
        },
        "golden.volume_bar": {
            "pricer_type": "VOLUME_BAR", "mean_take": 0.01, "px_take": 0.0001, "top_take": 0.01, "topstd_take": 0.01,
            "adjust": [0, 1], "stop_loss": 5, "take_profit": 10, "max_trades": 5, "flat_time": "14:55:00",
            "volume_thresh": 30, "trade_logic": "mean|px|top|std"
        },
        "golden.volume_reverse": {
            "pricer_type": "VOLUME_REVERSE", "mean_take": 0.01, "px_take": 0.0001, "std_take": 0.01,
            "adjust": [0, 1], "stop_loss": 5, "take_profit": 10, "base_volume_time": "09:15:00",
            "volume_thresh": 1.2, "checkpoints": ["09:45:00", "10:15:00", "14:00:00"],
            "flat_time": "14:55:00", "trade_logic": "mean|px|std", "one_reverse": "false"
        },
        "golden.daily": {
            "pricer_type": "DAILY_PLAIN", "ma5": 3190, "mr_ratio": 0.5, "ma_ratio": 0.5,
            "volume_prev1": 100000, "volume_prev2": 90000, "volume_ratio": 1.0, "take": 0.01, "low_take": 0.005,
            "capital": 1000000, "stop_loss": 0.02, "px_enter": 3200, "pos": 0, "fund_bias": 0
        },
        "golden.daily_short": {
            "pricer_type": "DAILY_PLAIN", "ma5": 3190, "mr_ratio": 0.5, "ma_ratio": 0.5,
            "volume_prev1": 100000, "volume_prev2": 90000, "volume_ratio": 1.0, "take": 0.01, "low_take": 0.005,
            "capital": 1000000, "stop_loss": 3300, "px_enter": 3200, "pos": -2, "fund_bias": 0
        },
        "golden.bartop": {
            "pricer_type": "BAR_TOP", "bar_size": 600, "take": 0.01, "hl_ratio": 0.5,
            "stop_loss": 5, "take_profit": 10, "top_size": 1
        },
        "golden.intraday_volume": {
            "pricer_type": "INTRADAY_VOLUME", "terminate": 3, "flat_time": "14:55:00",
            "open_volume_time": "09:00:30", "base_volume_time": "09:10:00",
            "checkpoints": ["09:20:00", "09:40:00", "10:00:00", "10:20:00", "14:00:00"],
            "volume_thresholds": { "09:20:00": 0.5, "09:40:00": 1.0, "10:00:00": 1.5, "10:20:00": 2.0, "14:00:00": 3.0 },
            "stops_sizes": { "5": 1, "10": 2 }
        }
    }
    )";

    // 各模式共用的字段，拼进上面每个策略。
    const char* k_common = R"(
        "trade_symbol": "rb", "size": 2, "max_loss": 10000000.0, "unrealized_max_loss": 10000000.0,
        "freeze_seconds": 300, "model_type": "delta", "stime": "09:00:00", "etime": "15:00:00",
        "trading_hours": ["09:00-10:15", "10:30-11:30", "13:30-15:00"], "exec_mode": "GFD_LIMIT",
        "soft_alert": 10, "hard_alert": 5, "big_sig_pos": 1.0, "big_sig_neg": -1.0, "big_sig_type": "fixed",
        "signals": { "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5, "rb_tv_TYPE_5s": 0.3 },
    )";

    std::string strategies_json()
    {
        std::string json = k_strategies;
        const std::string anchor = "\"pricer_type\"";
        for (size_t pos = json.find(anchor); pos != std::string::npos; pos = json.find(anchor, pos + std::string(k_common).size() + anchor.size()))
        {
            json.insert(pos, k_common);
        }
        return json;
    }

    std::string fmt(double value)
    {
        if (std::isnan(value)) return "nan";

        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6g", value);
        return buf;
    }

    std::string clock_of(uint64_t ns)
    {
        const uint64_t ms = ns / 1000000ULL;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%02llu:%02llu:%02llu.%03llu",
            static_cast<unsigned long long>(ms / 3600000ULL), static_cast<unsigned long long>(ms / 60000ULL % 60),
            static_cast<unsigned long long>(ms / 1000ULL % 60), static_cast<unsigned long long>(ms % 1000ULL));
        return buf;
    }

    // 驱动一个策略跑完一天，返回轨迹。
    class golden_run_t
    {
        public:
            explicit golden_run_t(const std::string& name)
              : td_(std::make_shared<strategy::fake::td_exchange_t>()),
                ss_(std::make_shared<regression_ss_fake_t>()),
                strategy_(regression_t::new_strategy(name, "20161111", td_, ss_))
            {
            }

            std::string run()
            {
                strategy_->start();
                emit_state(0);

                const double tick = 17.0;   // config_fake 里 rb 的 ticksize
                int64_t volume = 0;
                uint64_t index = 0;
                const std::vector<std::pair<uint64_t, uint64_t>> sessions{
                    { session_exchange_ns(8, 59, 30), session_exchange_ns(11, 31, 0) },
                    { session_exchange_ns(13, 29, 30), session_exchange_ns(15, 0, 30) } };

                for (const auto& session : sessions)
                {
                    for (uint64_t now = session.first; now <= session.second; now += 2000000000ULL, ++index)
                    {
                        const double x = static_cast<double>(index);
                        const double mid = 3200.0 + tick * std::round(8 * std::sin(x * 0.013) + 3 * std::sin(x * 0.11));
                        const double sig_a = 3 * std::sin(x * 0.07) + 2 * std::sin(x * 0.31);
                        const double sig_b = 2 * std::cos(x * 0.05) - 1.5 * std::sin(x * 0.23);
                        volume += 5 + static_cast<int64_t>(index * 7 % 13);

                        // 偶数 tick 因子与行情同一时刻（SAME_TICK 触发），奇数 tick 因子早 1ms
                        const uint64_t sig_time = (index % 2 == 0) ? now : now - 1000000ULL;
                        ss_->set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", sig_a, sig_time);
                        ss_->set_signal("rb_tv_TYPE_5s", sig_b, sig_time);
                        strategy_->recv(msg_t{ msg_t::PUB_SIG, nullptr });

                        bid_ = mid - tick / 2;
                        ask_ = mid + tick / 2;
                        ss_->update_md("rb", bid_, ask_, now);
                        auto* md = ss_->md_for_port("rb");
                        md->volume = volume;
                        md->openinterest = 100000 + static_cast<int64_t>(index * 3) - static_cast<int64_t>(index % 50) * 10;
                        if (std::isnan(open_px_)) open_px_ = high_px_ = low_px_ = mid;
                        high_px_ = std::max(high_px_, mid);
                        low_px_ = std::min(low_px_, mid);
                        md->open_price = open_px_;
                        md->highest_price = high_px_;
                        md->lowest_price = low_px_;
                        md->turnover = static_cast<double>(volume) * mid;
                        now_ = now;
                        strategy_->recv(msg_t{ msg_t::PUB_MKT, nullptr });

                        settle();
                        emit_state(now);
                    }
                }

                strategy_->stop();
                settle();
                emit_state(now_);
                return out_.str();
            }

        private:
            struct open_order_t
            {
                int64_t volume;
                double price;
            };

            // 处理 td 上的委托 / 撤单，直到策略不再发新单。
            void settle()
            {
                for (int round = 0; round < 64; ++round)
                {
                    bool any = false;
                    place_order_t place;
                    while (td_->dequeue(place))
                    {
                        any = true;
                        const uint64_t td_id = next_td_id_++;
                        out_ << clock_of(now_) << " PLC id=" << td_id << " vol=" << place.volume()
                             << " px=" << fmt(place.price()) << " tc=" << place.time_condition()
                             << " mkt=" << place.market_order() << " dir=" << place.direction() << "\n";
                        if (place.time_condition() == place_order_t::GFD && !place.market_order() && !crosses(place.volume(), place.price()))
                        {
                            open_[td_id] = open_order_t{ place.volume(), place.price() };
                            continue;
                        }

                        fill(td_id, place.volume(), place.price());
                    }

                    cancel_order_t abort;
                    while (td_->dequeue(abort))
                    {
                        any = true;
                        out_ << clock_of(now_) << " ABT id=" << abort.local_id() << "\n";
                        auto it = open_.find(abort.local_id());
                        if (it != open_.end())
                        {
                            const int64_t volume = it->second.volume;
                            open_.erase(it);
                            td_->on_order(abort.local_id(), order_result_t::CANCEL, 0, volume, 0, true);
                        }
                    }

                    // 行情走过挂单价位：成交
                    for (auto it = open_.begin(); it != open_.end(); )
                    {
                        if (crosses(it->second.volume, it->second.price))
                        {
                            any = true;
                            const auto order = it->second;
                            const uint64_t td_id = it->first;
                            out_ << clock_of(now_) << " FILL id=" << td_id << "\n";
                            it = open_.erase(it);
                            fill(td_id, order.volume, order.price);
                        }
                        else
                        {
                            ++it;
                        }
                    }

                    if (!any) return;
                }

                out_ << clock_of(now_) << " SETTLE did not converge\n";
            }

            bool crosses(int64_t volume, double price) const
            {
                return volume > 0 ? price >= ask_ : price <= bid_;
            }

            void fill(uint64_t td_id, int64_t volume, double price)
            {
                const double px = price > 0 ? price : (volume > 0 ? ask_ : bid_);
                td_->on_order(td_id, order_result_t::FILLED, volume, 0, px, true);
            }

            void emit_state(uint64_t now)
            {
                std::ostringstream state;
                state << "pos_sig=" << fmt(strategy_->get_pos_signal()) << " neg_sig=" << fmt(strategy_->get_neg_signal())
                      << " stop=" << strategy_->is_stop() << " pnl=" << fmt(strategy_->get_pnl())
                      << " slip=" << fmt(strategy_->get_slippage());
                if (state.str() != last_state_)
                {
                    last_state_ = state.str();
                    out_ << clock_of(now) << " STATE " << last_state_ << "\n";
                }
            }

            std::shared_ptr<strategy::fake::td_exchange_t> td_;
            std::shared_ptr<regression_ss_fake_t> ss_;
            std::shared_ptr<regression_t> strategy_;
            std::ostringstream out_;
            std::string last_state_;
            std::map<uint64_t, open_order_t> open_;   // 未成交 GFD，按 td 单号（撤单的 local_id 就是它）
            uint64_t next_td_id_ = 0;                  // fake td 按下单先后从 0 编号
            uint64_t now_ = 0;
            double bid_ = 0;
            double ask_ = 0;
            double open_px_ = NAN;
            double high_px_ = NAN;
            double low_px_ = NAN;
    };

    std::string golden_path(const std::string& mode)
    {
        return std::string(PLOUTUS_TEST_SOURCE_DIR) + "/strategy/golden/" + mode + ".txt";
    }

    void check_golden(const std::string& mode)
    {
        fake::config_t::init_conf();
        fake::config_t::_load_conf("strategy", strategies_json());
        const char* verbose = std::getenv("PLOUTUS_GOLDEN_VERBOSE");
        if (verbose && std::string(verbose) == "1") ploutus::log::logger_t::reset("", ploutus::log::logger_t::level_t::VERB);

        const std::string actual = golden_run_t("golden." + mode).run();
        const std::string path = golden_path(mode);
        const char* update = std::getenv("PLOUTUS_UPDATE_GOLDEN");
        if (update && std::string(update) == "1")
        {
            std::ofstream ofs(path, std::ios::binary);
            ofs << actual;
            REQUIRE(ofs.good());
            return;
        }

        std::ifstream ifs(path, std::ios::binary);
        REQUIRE(ifs.good());
        std::stringstream expected;
        expected << ifs.rdbuf();

        // 逐行比，失败时只报第一处不同
        std::istringstream a(actual);
        std::istringstream e(expected.str());
        std::string actual_line;
        std::string expected_line;
        int line = 0;
        while (true)
        {
            const bool more_a = static_cast<bool>(std::getline(a, actual_line));
            const bool more_e = static_cast<bool>(std::getline(e, expected_line));
            // 金标准文件在 Windows 检出或转成 CRLF 后行尾带 \r，比较前去掉
            if (!expected_line.empty() && expected_line.back() == '\r') expected_line.pop_back();
            ++line;
            if (!more_a && !more_e) break;

            INFO(mode << " line " << line);
            REQUIRE(actual_line == expected_line);
            REQUIRE(more_a == more_e);
        }
    }
} // namespace

TEST_CASE("pricer modes trade exactly as recorded", "[regression][golden]")
{
    for (const char* mode : { "mr", "mr_big", "same_tick", "pats", "swing", "bar_interval", "top",
                              "volume_bar", "volume_reverse", "daily", "daily_short", "bartop", "intraday_volume" })
    {
        SECTION(mode)
        {
            check_golden(mode);
        }
    }
}
