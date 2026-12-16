/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_merger_t 实现 — 多路行情先到先用、去重保序、断流 / 落后告警。
 *
 * 锁的约定（避免和下游 map_reducer、策略锁互相等待）：
 *   - table_mutex_：订阅表，叶子锁，持有时不调用外部、不再拿别的锁。
 *   - feed_t::deliver_mutex：同一订阅的 ACK 与 tick 判定 + 下发都在这把锁内，保证下发顺序。
 *   - feed_t::receptors_mutex：订阅状态与 receptor 列表，只在短临界区内访问，持有时不调用外部。
 *   顺序固定为 deliver_mutex → receptors_mutex；退订路径只拿 receptors_mutex，不碰 deliver_mutex。
 */

#include "md_merger_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/monitor/alert_center_t.h"

#include <ctime>
#include <atomic>
#include <cstdlib>
#include <map>
#include <deque>
#include <mutex>
#include <algorithm>
#include <exception>
#include <stdexcept>

using namespace std::chrono;
using namespace ploutus::exchange;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;

namespace
{
    const char* const k_log_tag = "[md_merger]";

    constexpr int64_t k_ms_per_day = 86400000;
    // 交易日时钟从前一天 18:00 起算：夜盘在前、日盘在后，同一交易日内单调递增。
    constexpr int64_t k_session_start_ms = 18LL * 3600000;
    // 交易日时钟回退超过 4 小时视为进入新交易日（盘中不会出现这么大的回退）。
    constexpr int64_t k_new_day_gap_ms = 4LL * 3600000;
    // 每个订阅记住最近下发的 tick 指纹数，用于识别其他路送来的重复 tick。
    constexpr size_t k_recent_ticks = 64;
    constexpr int64_t k_alarm_interval_ns = 60LL * 1000000000;

    int64_t steady_ns()
    {
        return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
    }

    int64_t wall_ms()
    {
        return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    }

    int64_t local_utc_offset_ms()
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_r(&now, &local);
        return static_cast<int64_t>(local.tm_gmtoff) * 1000;
    }

    int64_t time_of_day_ms(int64_t epoch_ms, int64_t utc_offset_ms)
    {
        const int64_t tod = (epoch_ms + utc_offset_ms) % k_ms_per_day;
        return tod < 0 ? tod + k_ms_per_day : tod;
    }

    int64_t session_clock_ms(int64_t time_of_day)
    {
        return time_of_day >= k_session_start_ms
            ? time_of_day - k_session_start_ms
            : time_of_day + (k_ms_per_day - k_session_start_ms);
    }

    int64_t to_ns(milliseconds value)
    {
        return duration_cast<nanoseconds>(value).count();
    }

    // 同一 tick 的指纹：不含日期（各柜台日期口径不一），只用所有柜台都有的字段。
    struct tick_key_t
    {
        int64_t session_ms = 0;
        int64_t volume = 0;
        double  last_price = 0;
        double  bid_price = 0;
        int64_t bid_volume = 0;
        double  ask_price = 0;
        int64_t ask_volume = 0;

        bool operator==(const tick_key_t& other) const
        {
            return session_ms == other.session_ms
                && volume == other.volume
                && last_price == other.last_price
                && bid_price == other.bid_price
                && bid_volume == other.bid_volume
                && ask_price == other.ask_price
                && ask_volume == other.ask_volume;
        }
    };

    // 累计成交量。各适配器口径不一：FTDC / DCE L2 的 volume 就是累计量、不填 total_volume；
    // sipui / remd 和回放样例的 volume 是单笔量，累计量在 total_volume。
    // 有 total_volume 就用它，否则用 volume。
    int64_t cumulative_volume(const market_data_t& data)
    {
        return data.has_total_volume() ? data.total_volume() : data.volume();
    }

    tick_key_t make_key(int64_t session_ms, const market_data_t& data)
    {
        tick_key_t key;
        key.session_ms = session_ms;
        key.volume = cumulative_volume(data);
        key.last_price = data.lastprice();
        if (data.bid_size() > 0)
        {
            key.bid_price = data.bid(0).price();
            key.bid_volume = data.bid(0).volume();
        }

        if (data.ask_size() > 0)
        {
            key.ask_price = data.ask(0).price();
            key.ask_volume = data.ask(0).volume();
        }

        return key;
    }

    enum class verdict_t
    {
        forward,     // 最先到达，下发
        duplicate,   // 其他路已下发过
        stale,       // 比已下发的 tick 旧
        rejected,    // 时间与本机相差过大
    };
}

struct md_merger_t::source_state_t
{
    std::string name;
    std::shared_ptr<sender_i> md;
    std::atomic<int64_t> last_tick_ns{ 0 };
    std::atomic<bool> silent{ false };
    std::atomic<uint64_t> first{ 0 };
    std::atomic<uint64_t> duplicate{ 0 };
    std::atomic<uint64_t> stale{ 0 };
    std::atomic<uint64_t> rejected{ 0 };
    std::atomic<int64_t> lag_ns_total{ 0 };
    std::atomic<uint64_t> lag_samples{ 0 };
    std::atomic<int64_t> lag_alarm_ns{ 0 };
    std::atomic<int64_t> skew_alarm_ns{ 0 };
};

class md_merger_t::impl_t : public std::enable_shared_from_this<impl_t>
{
    public:
        struct feed_t;

        // 每路每个订阅一个 leg：作为该路的 receptor，把回调转给 impl_t。
        class leg_t final : public receptor_i
        {
            public:
                leg_t(std::weak_ptr<impl_t> owner, std::weak_ptr<feed_t> feed, size_t source)
                  : owner_(std::move(owner)), feed_(std::move(feed)), source_(source)
                {
                }

                virtual void recv(const msg_t& msg) override final
                {
                    auto owner = owner_.lock();
                    auto feed = feed_.lock();
                    if (owner && feed) owner->on_leg_msg(*feed, source_, msg);
                }

            private:
                std::weak_ptr<impl_t> owner_;
                std::weak_ptr<feed_t> feed_;
                const size_t source_;
        };

        enum class ack_t
        {
            pending,
            accepted,
            rejected,
        };

        struct feed_t
        {
            feed_t(const subscription_t& subscription, std::string feed_key, size_t sources)
              : sub(subscription), key(std::move(feed_key)), responses(sources, 0)
            {
            }

            const subscription_t sub;
            const std::string key;
            std::vector<std::shared_ptr<leg_t>> legs;   // 创建后不再修改

            std::mutex receptors_mutex;
            ack_t ack = ack_t::pending;
            bool closed = false;
            std::vector<std::shared_ptr<receptor_i>> receptors;  // 已回 ACK，接收 PUB_MKT
            std::vector<std::shared_ptr<receptor_i>> waiting;    // 等 ACK

            std::mutex deliver_mutex;
            std::vector<int> responses;   // 各路订阅应答：0 未应答，1 接受，-1 拒绝
            bool has_last = false;
            int64_t last_session_ms = 0;
            int64_t last_volume = 0;
            std::deque<std::pair<tick_key_t, int64_t>> recent;   // 最近下发的 tick 指纹 + 到达时间
            int64_t last_forward_ns = 0;
            int64_t stale_since_ns = 0;
            bool has_event = false;
            int64_t last_seq = 0;
            int64_t last_event_session_ms = 0;
            int sticky_source = -1;
        };

        impl_t(std::vector<source_t> sources, options_t options)
          : options_(options), utc_offset_ms_(local_utc_offset_ms())
        {
            if (sources.empty()) throw std::invalid_argument("md_merger_t: at least one source is required");

            for (auto& source : sources)
            {
                if (!source.second) throw std::invalid_argument("md_merger_t: source '" + source.first + "' is null");

                auto state = std::make_unique<source_state_t>();
                state->name = std::move(source.first);
                state->md = std::move(source.second);
                sources_.push_back(std::move(state));
            }
        }

        // 析构前退掉各路订阅，各路之后的回调因 owner 失效被忽略。
        void shutdown()
        {
            std::vector<std::shared_ptr<feed_t>> feeds;
            {
                std::lock_guard<std::mutex> lock(table_mutex_);
                for (auto& item : feeds_)
                {
                    feeds.push_back(item.second);
                }

                feeds_.clear();
            }

            for (auto& feed : feeds)
            {
                unsubscribe_sources(*feed);
            }
        }

        void send(msg_t& req, const std::shared_ptr<receptor_i>& receptor)
        {
            switch (req.type)
            {
                case msg_t::SUB_MKT:
                    subscribe(*static_cast<const subscription_t*>(req.buf), receptor);
                    break;

                case msg_t::UNS_MKT:
                    unsubscribe(*static_cast<const unsubscription_t*>(req.buf), receptor);
                    break;

                default:
                    PLOUTUS_LOGE("{} unsupported request type={}", k_log_tag, static_cast<int>(req.type));
                    break;
            }
        }

        void shutdown_sources()
        {
            for (const auto& source : sources_)
            {
                auto* lifecycle = dynamic_cast<ploutus::i::lifecycle_i*>(source->md.get());
                if (!lifecycle) continue;

                try
                {
                    lifecycle->shutdown();
                    PLOUTUS_LOGI("{} source shut down source={}", k_log_tag, source->name);
                }
                catch (const std::exception& e)
                {
                    PLOUTUS_LOGE("{} source shutdown failed source={} error={}", k_log_tag, source->name, e.what());
                }
            }
        }

        std::vector<source_stats_t> stats() const
        {
            const int64_t now = steady_ns();
            std::vector<source_stats_t> result;
            for (const auto& source : sources_)
            {
                source_stats_t item;
                item.name = source->name;
                item.first = source->first.load();
                item.duplicate = source->duplicate.load();
                item.stale = source->stale.load();
                item.rejected = source->rejected.load();
                const uint64_t samples = source->lag_samples.load();
                item.avg_lag_ms = samples ? static_cast<double>(source->lag_ns_total.load()) / samples / 1e6 : 0;
                item.silent = source->silent.load();
                const int64_t last = source->last_tick_ns.load();
                item.last_tick_age_ms = last ? (now - last) / 1000000 : -1;
                result.push_back(item);
            }

            return result;
        }

        void on_leg_msg(feed_t& feed, size_t source, const msg_t& msg)
        {
            switch (msg.type)
            {
                case msg_t::ACK_MKT:
                    on_ack(feed, source, *static_cast<const subscription_result_t*>(msg.buf));
                    break;

                case msg_t::PUB_MKT:
                    on_tick(feed, source, msg);
                    break;

                case msg_t::AKU_MKT:
                    break;

                default:
                    PLOUTUS_LOGW("{} unexpected message type={} source={}", k_log_tag, static_cast<int>(msg.type), sources_[source]->name);
                    break;
            }
        }

    private:
        static std::string make_feed_key(const subscription_t& sub)
        {
            return sub.name() + '\x1f' + std::to_string(sub.data_type());
        }

        std::shared_ptr<feed_t> make_feed(const subscription_t& sub, const std::string& key)
        {
            auto feed = std::make_shared<feed_t>(sub, key, sources_.size());
            for (size_t i = 0; i < sources_.size(); ++i)
            {
                feed->legs.push_back(std::make_shared<leg_t>(weak_from_this(), feed, i));
            }

            return feed;
        }

        void subscribe(const subscription_t& sub, const std::shared_ptr<receptor_i>& receptor)
        {
            const std::string key = make_feed_key(sub);
            for (;;)
            {
                std::shared_ptr<feed_t> feed;
                bool created = false;
                {
                    std::lock_guard<std::mutex> lock(table_mutex_);
                    auto& slot = feeds_[key];
                    if (!slot)
                    {
                        slot = make_feed(sub, key);
                        created = true;
                    }

                    feed = slot;
                }

                if (!add_receptor(*feed, receptor))
                {
                    erase_feed(feed);
                    continue;
                }

                if (created)
                {
                    PLOUTUS_LOGI("{} subscribe name={} data_type={} sources={}", k_log_tag, sub.name(), sub.data_type(), sources_.size());
                    subscribe_sources(*feed);
                }

                return;
            }
        }

        // 已有订阅：已接受则立即回 ACK，等待中则排队，已拒绝则回拒绝。订阅已关闭时返回 false。
        bool add_receptor(feed_t& feed, const std::shared_ptr<receptor_i>& receptor)
        {
            std::lock_guard<std::mutex> deliver(feed.deliver_mutex);
            ack_t ack;
            {
                std::lock_guard<std::mutex> lock(feed.receptors_mutex);
                if (feed.closed) return false;

                ack = feed.ack;
                switch (ack)
                {
                    case ack_t::pending:
                        feed.waiting.push_back(receptor);
                        return true;

                    case ack_t::accepted:
                        feed.receptors.push_back(receptor);
                        break;

                    case ack_t::rejected:
                        break;
                }
            }

            reply_ack(feed, receptor, ack == ack_t::accepted);
            return true;
        }

        void subscribe_sources(feed_t& feed)
        {
            for (size_t i = 0; i < sources_.size(); ++i)
            {
                subscription_t sub = feed.sub;
                msg_t msg = { msg_t::SUB_MKT, &sub };
                try
                {
                    sources_[i]->md->send(msg, feed.legs[i]);
                }
                catch (const std::exception& e)
                {
                    PLOUTUS_LOGE("{} subscribe failed name={} source={} error={}", k_log_tag, feed.sub.name(), sources_[i]->name, e.what());
                    subscription_result_t result;
                    result.set_name(feed.sub.name());
                    result.set_is_accept(false);
                    on_ack(feed, i, result);
                }
            }
        }

        void unsubscribe_sources(feed_t& feed)
        {
            for (size_t i = 0; i < sources_.size(); ++i)
            {
                unsubscription_t uns;
                uns.set_name(feed.sub.name());
                msg_t msg = { msg_t::UNS_MKT, &uns };
                try
                {
                    sources_[i]->md->send(msg, feed.legs[i]);
                }
                catch (const std::exception& e)
                {
                    PLOUTUS_LOGE("{} unsubscribe failed name={} source={} error={}", k_log_tag, feed.sub.name(), sources_[i]->name, e.what());
                }
            }
        }

        void erase_feed(const std::shared_ptr<feed_t>& feed)
        {
            std::lock_guard<std::mutex> lock(table_mutex_);
            auto it = feeds_.find(feed->key);
            if (it != feeds_.end() && it->second == feed) feeds_.erase(it);
        }

        // 与 FTDC 行情一致：退掉该 receptor 的全部订阅，回一条 AKU_MKT。
        void unsubscribe(const unsubscription_t& uns, const std::shared_ptr<receptor_i>& receptor)
        {
            std::vector<std::shared_ptr<feed_t>> feeds;
            {
                std::lock_guard<std::mutex> lock(table_mutex_);
                for (auto& item : feeds_)
                {
                    feeds.push_back(item.second);
                }
            }

            for (auto& feed : feeds)
            {
                bool now_empty = false;
                {
                    std::lock_guard<std::mutex> lock(feed->receptors_mutex);
                    auto drop = [&receptor](std::vector<std::shared_ptr<receptor_i>>& list)
                    {
                        list.erase(std::remove(list.begin(), list.end(), receptor), list.end());
                    };
                    const size_t before = feed->receptors.size() + feed->waiting.size();
                    drop(feed->receptors);
                    drop(feed->waiting);
                    const size_t after = feed->receptors.size() + feed->waiting.size();
                    if (!feed->closed && before != after && after == 0)
                    {
                        feed->closed = true;
                        now_empty = true;
                    }
                }

                if (now_empty)
                {
                    erase_feed(feed);
                    PLOUTUS_LOGI("{} unsubscribe name={}", k_log_tag, feed->sub.name());
                    unsubscribe_sources(*feed);
                }
            }

            unsubscription_result_t result;
            result.set_name(uns.name());
            result.set_is_complete(true);
            msg_t msg = { msg_t::AKU_MKT, &result };
            receptor->recv(msg);
        }

        void reply_ack(const feed_t& feed, const std::shared_ptr<receptor_i>& receptor, bool accept)
        {
            subscription_result_t result;
            result.set_name(feed.sub.name());
            result.set_is_accept(accept);
            msg_t msg = { msg_t::ACK_MKT, &result };
            receptor->recv(msg);
        }

        void on_ack(feed_t& feed, size_t source, const subscription_result_t& result)
        {
            std::vector<std::shared_ptr<receptor_i>> notify;
            bool accept_now = false;
            bool reject_now = false;
            std::lock_guard<std::mutex> deliver(feed.deliver_mutex);
            {
                std::lock_guard<std::mutex> lock(feed.receptors_mutex);
                feed.responses[source] = result.is_accept() ? 1 : -1;
                if (result.is_accept() && feed.ack == ack_t::pending)
                {
                    feed.ack = ack_t::accepted;
                    notify.swap(feed.waiting);
                    feed.receptors.insert(feed.receptors.end(), notify.begin(), notify.end());
                    accept_now = true;
                }
                else if (!result.is_accept() && feed.ack == ack_t::pending
                    && std::all_of(feed.responses.begin(), feed.responses.end(), [](int r) { return r < 0; }))
                {
                    feed.ack = ack_t::rejected;
                    feed.closed = true;
                    notify.swap(feed.waiting);
                    reject_now = true;
                }
            }

            if (result.is_accept())
                PLOUTUS_LOGI("{} source accepted name={} source={}", k_log_tag, feed.sub.name(), sources_[source]->name);
            else
                PLOUTUS_LOGW("{} source rejected name={} source={} (no backup from this source)", k_log_tag, feed.sub.name(), sources_[source]->name);

            if (reject_now)
            {
                PLOUTUS_LOGE("{} all sources rejected name={}", k_log_tag, feed.sub.name());
                monitor::raise_alert(monitor::severity_t::critical, "md_merger", "md_subscribe_rejected",
                    fmt::format("all market data sources rejected the subscription name={}", feed.sub.name()));
            }

            if (accept_now || reject_now)
            {
                for (auto& receptor : notify)
                {
                    reply_ack(feed, receptor, accept_now);
                }
            }

            if (reject_now) erase_feed_by_key(feed);
        }

        void erase_feed_by_key(const feed_t& feed)
        {
            std::lock_guard<std::mutex> lock(table_mutex_);
            auto it = feeds_.find(feed.key);
            if (it != feeds_.end() && it->second.get() == &feed) feeds_.erase(it);
        }

        // 记录到达时间，检查其他路是否断流、本路是否恢复。
        void note_arrival(size_t index, int64_t now)
        {
            auto& me = *sources_[index];
            me.last_tick_ns.store(now);
            const int64_t silence_ns = to_ns(options_.silence_alarm);
            // 全部沉寂超过告警阈值（休市、午休）后重新开始计时，避免开盘时慢的那一路被误报。
            const int64_t previous_any = last_any_tick_ns_.exchange(now);
            if (previous_any == 0 || now - previous_any >= silence_ns) active_since_ns_.store(now);

            if (me.silent.exchange(false))
            {
                PLOUTUS_LOGW("{} source recovered source={}", k_log_tag, me.name);
                monitor::raise_alert(monitor::severity_t::info, "md_merger", "md_source_recovered", fmt::format("market data source recovered source={}", me.name));
            }

            if (silence_ns <= 0) return;

            const int64_t active_since = active_since_ns_.load();
            for (size_t i = 0; i < sources_.size(); ++i)
            {
                if (i == index) continue;

                auto& other = *sources_[i];
                const int64_t since = std::max(other.last_tick_ns.load(), active_since);
                if (now - since >= silence_ns && !other.silent.exchange(true))
                {
                    PLOUTUS_LOGE("{} source silent source={} silent_ms={} active_source={}", k_log_tag, other.name, (now - since) / 1000000, me.name);
                    monitor::raise_alert(monitor::severity_t::warning, "md_merger", "md_source_silent", fmt::format("market data source silent, "
                        "served by the others source={} silent_ms={} active_source={}", other.name, (now - since) / 1000000, me.name));
                }
            }
        }

        void on_tick(feed_t& feed, size_t index, const msg_t& msg)
        {
            const int64_t now = steady_ns();
            note_arrival(index, now);
            auto& source = *sources_[index];
            const auto& data = *static_cast<const market_data_t*>(msg.buf);

            std::lock_guard<std::mutex> deliver(feed.deliver_mutex);
            std::vector<std::shared_ptr<receptor_i>> targets;
            {
                std::lock_guard<std::mutex> lock(feed.receptors_mutex);
                if (feed.ack != ack_t::accepted) return;

                targets = feed.receptors;
            }

            int64_t lag_ns = -1;
            const bool is_event = data.has_l2_order() || data.has_l2_trade();
            const verdict_t verdict = is_event ? classify_event(feed, index, data, now) : classify_snapshot(feed, index, data, now, lag_ns);
            switch (verdict)
            {
                case verdict_t::forward:
                    ++source.first;
                    for (auto& receptor : targets)
                    {
                        receptor->recv(msg);
                    }
                    break;

                case verdict_t::duplicate:
                    ++source.duplicate;
                    if (lag_ns >= 0) record_lag(source, feed, lag_ns, now);
                    break;

                case verdict_t::stale:
                    ++source.stale;
                    break;

                case verdict_t::rejected:
                    ++source.rejected;
                    if (now - source.skew_alarm_ns.load() >= k_alarm_interval_ns)
                    {
                        source.skew_alarm_ns.store(now);
                        PLOUTUS_LOGW("{} tick time far from local clock, dropped name={} source={} exchange_ns={}", k_log_tag, feed.sub.name(), source.name, data.timestamps().exchange());
                    }
                    break;
            }
        }

        void record_lag(source_state_t& source, const feed_t& feed, int64_t lag_ns, int64_t now)
        {
            source.lag_ns_total += lag_ns;
            ++source.lag_samples;
            if (lag_ns >= to_ns(options_.lag_alarm) && now - source.lag_alarm_ns.load() >= k_alarm_interval_ns)
            {
                source.lag_alarm_ns.store(now);
                PLOUTUS_LOGW("{} source lagging name={} source={} lag_ms={}", k_log_tag, feed.sub.name(), source.name, lag_ns / 1000000);
            }
        }

        bool clock_skew_too_large(int64_t time_of_day) const
        {
            const int64_t max_skew = options_.max_clock_skew.count();
            if (max_skew <= 0) return false;

            const int64_t local = time_of_day_ms(wall_ms(), utc_offset_ms_);
            int64_t diff = std::llabs(time_of_day - local);
            diff = std::min(diff, k_ms_per_day - diff);
            return diff > max_skew;
        }

        int64_t session_of(const market_data_t& data, int64_t& time_of_day) const
        {
            const int64_t epoch_ms = static_cast<int64_t>(data.timestamps().exchange() / 1000000);
            time_of_day = time_of_day_ms(epoch_ms, utc_offset_ms_);
            return session_clock_ms(time_of_day);
        }

        verdict_t classify_snapshot(feed_t& feed, size_t index, const market_data_t& data, int64_t now, int64_t& lag_ns)
        {
            int64_t time_of_day = 0;
            const int64_t session = session_of(data, time_of_day);
            if (feed.has_last && clock_skew_too_large(time_of_day)) return verdict_t::rejected;

            const tick_key_t key = make_key(session, data);
            for (const auto& entry : feed.recent)
            {
                if (entry.first == key)
                {
                    lag_ns = now - entry.second;
                    return verdict_t::duplicate;
                }
            }

            const int64_t volume = cumulative_volume(data);
            bool new_day = false;
            if (feed.has_last)
            {
                new_day = session + k_new_day_gap_ms < feed.last_session_ms;
                const bool older = volume < feed.last_volume
                    || (volume == feed.last_volume && session < feed.last_session_ms);
                if (!new_day && older)
                {
                    if (!stalled(feed, now)) return verdict_t::stale;

                    PLOUTUS_LOGE("{} no tick forwarded for too long, reset baseline name={} source={} last_volume={} tick_volume={}",
                        k_log_tag, feed.sub.name(), sources_[index]->name, feed.last_volume, volume);
                    new_day = true;
                }
            }

            if (!feed.has_last || new_day)
            {
                feed.last_session_ms = session;
                feed.last_volume = volume;
            }
            else
            {
                feed.last_session_ms = std::max(feed.last_session_ms, session);
                feed.last_volume = std::max<int64_t>(feed.last_volume, volume);
            }

            feed.has_last = true;
            feed.recent.emplace_back(key, now);
            if (feed.recent.size() > k_recent_ticks) feed.recent.pop_front();

            feed.last_forward_ns = now;
            feed.stale_since_ns = 0;
            return verdict_t::forward;
        }

        // 只收到旧 tick 且已有 stall_reset 没下发任何 tick：认为基准被坏数据污染。
        bool stalled(feed_t& feed, int64_t now) const
        {
            if (feed.stale_since_ns == 0) feed.stale_since_ns = now;

            const int64_t limit = to_ns(options_.stall_reset);
            return limit > 0 && now - feed.stale_since_ns >= limit && now - feed.last_forward_ns >= limit;
        }

        verdict_t classify_event(feed_t& feed, size_t index, const market_data_t& data, int64_t now)
        {
            int64_t time_of_day = 0;
            const int64_t session = session_of(data, time_of_day);
            if (feed.has_event && clock_skew_too_large(time_of_day)) return verdict_t::rejected;

            const int64_t seq = data.has_l2_order() ? data.l2_order().seq_num() : data.l2_trade().seq_num();
            if (seq > 0)
            {
                if (feed.has_event && session + k_new_day_gap_ms < feed.last_event_session_ms)
                {
                    feed.last_seq = 0;
                    feed.last_event_session_ms = session;
                }

                if (feed.has_event && seq <= feed.last_seq) return verdict_t::duplicate;

                feed.has_event = true;
                feed.last_seq = seq;
                feed.last_event_session_ms = std::max(feed.last_event_session_ms, session);
                feed.last_forward_ns = now;
                return verdict_t::forward;
            }

            // 没有序号无法跨路去重：固定用一路，这一路断流后换到当前送达的这一路。
            if (feed.sticky_source < 0 || sources_[feed.sticky_source]->silent.load())
            {
                if (feed.sticky_source >= 0)
                {
                    PLOUTUS_LOGW("{} switch event source name={} from={} to={}", k_log_tag, feed.sub.name(), sources_[feed.sticky_source]->name, sources_[index]->name);
                }

                feed.sticky_source = static_cast<int>(index);
            }

            feed.has_event = true;
            return feed.sticky_source == static_cast<int>(index) ? verdict_t::forward : verdict_t::duplicate;
        }

    private:
        std::mutex table_mutex_;
        const options_t options_;
        const int64_t utc_offset_ms_;
        std::atomic<int64_t> active_since_ns_{ 0 };
        std::atomic<int64_t> last_any_tick_ns_{ 0 };
        std::vector<std::unique_ptr<source_state_t>> sources_;
        std::map<std::string, std::shared_ptr<feed_t>> feeds_;
};

md_merger_t::md_merger_t(std::vector<source_t> sources)
  : md_merger_t(std::move(sources), options_t())
{
}

md_merger_t::md_merger_t(std::vector<source_t> sources, options_t options)
  : impl_(std::make_shared<impl_t>(std::move(sources), options))
{
}

md_merger_t::~md_merger_t()
{
    impl_->shutdown();
}

void md_merger_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    impl_->send(req, receptor);
}

std::vector<md_merger_t::source_stats_t> md_merger_t::stats() const
{
    return impl_->stats();
}

void md_merger_t::shutdown()
{
    impl_->shutdown();
    impl_->shutdown_sources();
}
