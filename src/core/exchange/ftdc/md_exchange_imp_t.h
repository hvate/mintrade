/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_imp_t — CTP/FTDC 行情 SPI 模板：深度快照 → protobuf market_data_t → md_monitor 分发。
 *
 * md_traits 将 CTP 字段映射为 contract/bid/ask/成交量等。柜台回调线程把每条 tick 按合约交给固定的分发线程
 * （每个分发线程一条 SPSC 无锁队列，见 spsc_dispatch_pool），分发线程转换后推给各 SUB_SYM receptor。
 */
#ifndef __PLOUTUS_EXCHANGE_FTDC_MD_EXCHANGE_IMP_T__
#define __PLOUTUS_EXCHANGE_FTDC_MD_EXCHANGE_IMP_T__

#include "ploutus/log/logger_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/utils/cstr_copy.h"
#include "ploutus/utils/gbk_to_utf8.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/utils/worker_count.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/exchange/md_monitor_t.h"
#include "ploutus/monitor/alert_center_t.h"
#include "ploutus/utils/spsc_dispatch_pool.h"
#include "ploutus/exchange/md_dispatch_options_t.h"

#include <map>
#include <set>
#include <mutex>
#include <atomic>
#include <chrono>
#include <vector>
#include <thread>
#include <cstring>
#include <cassert>
#include <sstream>      // 适配器里特化的 md_traits 有的用 ostringstream，靠这里带进来
#include <iomanip>
#include <unistd.h>
#include <algorithm>
#include <stdexcept>
#include <functional>
#include <type_traits>
#include <string_view>
#include <condition_variable>

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            using ploutus::i::receptor_i;
            using ploutus::protobuf::msg_t;
            using ploutus::time::calendar_time_t;
            using ploutus::exchange::md_monitor_t;
            using ploutus::utils::spsc_dispatch_pool;
            using ploutus::exchange::md_dispatch_options_t;
            using ploutus::protobuf::market_data_t;
            using ploutus::protobuf::subscription_t;
            using ploutus::protobuf::unsubscription_t;
            using ploutus::protobuf::subscription_result_t;
            using ploutus::protobuf::unsubscription_result_t;

            /* 写 CTP 风格的定长时间字段 "HH:MM:SS"（char[9]）：不用 snprintf，避开 -Wformat-truncation */
            inline void ftdc_write_hms(char (&buf)[9], int hour, int min, int sec)
            {
                if (hour < 0) hour = 0;
                else if (hour > 99) hour = 99;
                if (min < 0) min = 0;
                else if (min > 99) min = 99;
                if (sec < 0) sec = 0;
                else if (sec > 99) sec = 99;

                buf[0] = static_cast<char>('0' + hour/10);
                buf[1] = static_cast<char>('0' + hour%10);
                buf[2] = ':';
                buf[3] = static_cast<char>('0' + min/10);
                buf[4] = static_cast<char>('0' + min%10);
                buf[5] = ':';
                buf[6] = static_cast<char>('0' + sec/10);
                buf[7] = static_cast<char>('0' + sec%10);
                buf[8] = '\0';
            }

            inline void ftdc_write_yyyymmdd(char (&buf)[9], int day)
            {
                if (day < 0) day = 0;
                else if (day > 99999999) day = 99999999;

                for (int i = 7; i >= 0; --i)
                {
                    buf[i] = static_cast<char>('0' + day % 10);
                    day /= 10;
                }
                buf[8] = '\0';
            }

            /* 定长 char 数组字段 → string：不要求以 '\0' 结尾（有的柜台把 8 位日期填满 char[8]） */
            template<size_t N>
            inline std::string ftdc_field_str(const char (&field)[N])
            {
                return std::string(field, strnlen(field, N));
            }

            /*
             * 合约字段 → string_view：定长数组按数组长度找结尾；有的包装层给的是 char*，按 '\0' 结尾（空指针为空串）。
             * 指向原字段，字段失效前用完
             */
            template<typename field_t>
            inline std::string_view ftdc_instrument_view(const field_t& field)
            {
                if constexpr (std::is_array_v<field_t>)
                {
                    return std::string_view(field, strnlen(field, sizeof(field)));
                }
                else
                {
                    return field ? std::string_view(field) : std::string_view();
                }
            }

            /* 合约字段 → string，规则同 ftdc_instrument_view */
            template<typename field_t>
            inline std::string ftdc_instrument_str(const field_t& field)
            {
                return std::string(ftdc_instrument_view(field));
            }

            template<typename md_data_field_t>
            struct md_traits
            {
                /* ActionDay 没填时用本机日期 */
                static std::string to_date(const md_data_field_t& data)
                {
                    if (data.ActionDay[0] == '\0') return calendar_time_t::local_time().date_str();

                    return ftdc_field_str(data.ActionDay);
                }

                /* "HH:MM:SS.mmm"。每个 tick 都要算，直接拼字符，不走 ostringstream */
                static std::string to_time(const md_data_field_t& data)
                {
                    std::string time = ftdc_field_str(data.UpdateTime);
                    const unsigned millisec = static_cast<uint16_t>(data.UpdateMillisec);
                    time.push_back('.');
                    if (millisec < 1000)
                    {
                        time.push_back(static_cast<char>('0' + millisec / 100));
                        time.push_back(static_cast<char>('0' + millisec / 10 % 10));
                        time.push_back(static_cast<char>('0' + millisec % 10));
                    }
                    else
                    {
                        time += std::to_string(millisec);
                    }
                    return time;
                }
            };

            template<typename md_data_field_t>
            struct md_day_traits
            {
                static std::string to_trade_day(const md_data_field_t& data)
                {
                    return ftdc_field_str(data.TradingDay);
                }
            };

            template<typename md_data_field_t>
            struct to_core_market_data_t
            {
                public:
                    void operator() (market_data_t& to, const md_data_field_t& from, uint64_t nano_since_epoch)
                    {
                        to.set_contract(from.InstrumentID);
                        to.mutable_timestamps()->set_exchange(calendar_time_t(md_traits<md_data_field_t>::to_date(from), md_traits<md_data_field_t>::to_time(from)).nano_since_epoch());
                        to.mutable_timestamps()->set_dataserver(nano_since_epoch);
                        to.set_lastprice(from.LastPrice);
                        to.set_volume(from.Volume);

                        if (to.bid_size() > 1) to.clear_bid();

                        auto bid = to.bid_size() > 0 ? to.mutable_bid(0) : to.add_bid();
                        bid->set_price(from.BidPrice1);
                        bid->set_volume(from.BidVolume1);

                        if (to.ask_size() > 1) to.clear_ask();

                        auto ask = to.ask_size() > 0 ? to.mutable_ask(0) : to.add_ask();
                        ask->set_price(from.AskPrice1);
                        ask->set_volume(from.AskVolume1);
                        to.set_tradingday(md_day_traits<md_data_field_t>::to_trade_day(from));
                    }
            };

            /* 第 2～5 档取 BidPrice[1..4] 这类数组字段；CTP 等字段名不同的柜台在适配器里特化 */
            template<typename md_data_field_t>
            struct to_l5_market_data_t : public to_core_market_data_t<md_data_field_t>
            {
                public:
                    void operator() (market_data_t& to, const md_data_field_t& from, uint64_t nano_since_epoch)
                    {
                        to_core_market_data_t<md_data_field_t>::operator()(to, from, nano_since_epoch);
                        for (int level = 1; level < 5; ++level)
                        {
                            auto bid = to.bid_size() > level ? to.mutable_bid(level) : to.add_bid();
                            auto ask = to.ask_size() > level ? to.mutable_ask(level) : to.add_ask();
                            bid->set_price(from.BidPrice[level]);
                            bid->set_volume(from.BidVolume[level]);
                            ask->set_price(from.AskPrice[level]);
                            ask->set_volume(from.AskVolume[level]);
                        }
                    }
            };

            template<typename md_data_field_t>
            struct to_market_data_t : public to_core_market_data_t<md_data_field_t>
            {
                public:
                    void operator() (market_data_t& to, const md_data_field_t& from, uint64_t nano_since_epoch)
                    {
                        to.set_turnover(from.Turnover);
                        to.set_openinterest(from.OpenInterest);
                        to_core_market_data_t<md_data_field_t>::operator()(to, from, nano_since_epoch);
                    }
            };

            template<typename md_data_field_t>
            struct to_ex_market_data_t : public to_market_data_t<md_data_field_t>
            {
                public:
                    void operator() (market_data_t& to, const md_data_field_t& from, uint64_t nano_since_epoch)
                    {
                        to_market_data_t<md_data_field_t>::operator()(to, from, nano_since_epoch);
                        to.set_open_price(from.OpenPrice);
                        to.set_max_price(from.UpperLimitPrice);
                        to.set_min_price(from.LowerLimitPrice);
                        to.set_highest_price(from.HighestPrice);
                        to.set_lowest_price(from.LowestPrice);
                    }
            };

            /*
             * 分发线程的任务：一条快照和本机收到的时间（纳秒）。整条按字节拷进 SPSC 队列，所以只放可平凡复制的字段；
             * 推给谁由分发线程处理时再查。一个 tick 一个任务，只转换一次
             */
            template<typename md_data_field_t>
            struct md_tick_task_t
            {
                md_data_field_t raw;
                uint64_t received_ns;
            };

            // 每个分发线程的队列能排多少条 tick。排满时柜台回调线程等空位（不丢 tick），这期间所有合约都停推
            inline constexpr size_t kMdDispatchCapacity = 1024;

            template <
            typename md_api_t,
            typename md_spi_i,
            typename md_loginreq_field_t,
            typename md_loginrsp_field_t,
            typename md_instr_field_t,
            typename md_data_field_t,
            typename md_rsp_field_t,
            typename md_data_converter_t = to_market_data_t<md_data_field_t>>

            class md_exchange_imp_t :
                public md_spi_i,
                public spsc_dispatch_pool<md_tick_task_t<md_data_field_t>, kMdDispatchCapacity>,
                private md_monitor_t
            {
                private:
                    typedef std::function<md_api_t*()> create_phost_func_t;
                    typedef md_tick_task_t<md_data_field_t> tick_task_t;
                    typedef spsc_dispatch_pool<tick_task_t, kMdDispatchCapacity> dispatch_pool_t;

                    static constexpr size_t kSubscribeBatch = 30;   // 一次 SubscribeMarketData 最多带的合约数

                    static md_api_t* create_default_api()
                    {
                        return md_api_t::CreateFtdcMdApi();
                    }

                public:
                    // 订阅应答。先在锁里把这个合约「订阅中」的 receptor 摘出来、改完状态，再放锁回 ACK：
                    // receptor 在 ACK 里再订阅 / 退订看到的是改完的状态，也不会和 receptor 自己的锁互等。
                    virtual void OnRspSubMarketData(md_instr_field_t* pSpecificInstrument, md_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                    {
                        PLOUTUS_LOGD("[ftdc_md] OnRspSubMarketData isLast {} requestID {}", bIsLast, nRequestID);
                        const bool failed = pRspInfo && pRspInfo->ErrorID != 0;
                        if (!pSpecificInstrument)
                        {
                            // 不知道是哪个合约。CTP 的订阅应答 nRequestID 都是 0，分不出是哪一批，
                            // 「订阅中」的不动，以之后逐个合约的应答为准；一直没应答的，重新登录后补订
                            std::lock_guard<std::recursive_mutex> lock(mutex_);
                            if (failed)
                            {
                                PLOUTUS_LOGE("[ftdc_md] OnRspSubMarketData: error without instrument (ErrorID={} {}), pending={} wait for their own responses",
                                    pRspInfo->ErrorID,
                                    ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg),
                                    subscribing_.size());
                            }
                            else
                            {
                                PLOUTUS_LOGW("[ftdc_md] OnRspSubMarketData: null instrument, requestID={}", nRequestID);
                            }
                            return;
                        }

                        const std::string instrument = ftdc_instrument_str(pSpecificInstrument->InstrumentID);
                        std::vector<std::shared_ptr<receptor_i>> waiting;
                        {
                            std::lock_guard<std::recursive_mutex> lock(mutex_);
                            const auto range = subscribing_.equal_range(instrument);
                            for (auto it = range.first; it != range.second; ++it)
                            {
                                waiting.push_back(it->second);
                            }
                            subscribing_.erase(range.first, range.second);
                            const bool resubscribed = resubscribing_.erase(instrument) != 0;

                            if (failed)
                            {
                                PLOUTUS_LOGE("[ftdc_md] Subscription of {} failed: Error Code - {} Error Message - {}",
                                    instrument,
                                    pRspInfo->ErrorID,
                                    ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg));
                                // 断线前订上的合约补订失败：不再算「已订上」，新来的订阅照常发给柜台；
                                // 已登记的 receptor 留着，下次重新登录时再补订
                                if (resubscribed && subscribed_.erase(instrument) != 0)
                                {
                                    resubscribe_failed_.insert(instrument);
                                    PLOUTUS_LOGE("[ftdc_md] Resubscription of {} after reconnect failed, no ticks for it until it is subscribed again",
                                        instrument);
                                    monitor::raise_alert(monitor::severity_t::critical, "md:" + ip_, "md_resubscribe_failed", fmt::format(
                                        "resubscription after reconnect failed, no ticks until subscribed again contract={} error={}", instrument,
                                        pRspInfo->ErrorID));
                                }
                            }
                            else if (!waiting.empty() || resubscribed)
                            {
                                subscribed_.insert(instrument);
                                resubscribe_failed_.erase(instrument);
                                for (const auto& receptor : waiting)
                                {
                                    acking_.emplace(instrument, receptor);
                                }
                                PLOUTUS_LOGI("[ftdc_md] {} of {} succeeded receptors={}",
                                    resubscribed ? "Resubscription" : "Subscription",
                                    instrument,
                                    waiting.size());
                            }
                            else
                            {
                                // 重复的应答，或者发出去之后没人要了（已退订）
                                PLOUTUS_LOGW("[ftdc_md] Subscription of {} answered with no one waiting, ignored", instrument);
                            }
                        }

                        if (failed)
                        {
                            reject_subscriptions(instrument, waiting);
                        }
                        else
                        {
                            accept_subscriptions(instrument, waiting);
                        }
                    }

                    // 柜台回调线程上：整条快照拷进这个合约的分发线程的队列就返回，查订阅者、转换、推送都在分发线程上做。
                    // 分发队列是 SPSC：同一时刻只能有一个线程调这里。CTP 行情 API 只在一个线程上回调，满足这个前提
                    virtual void OnRtnDepthMarketData(md_data_field_t* pDepthMarketData) override final
                    {
                        if (!pDepthMarketData)
                        {
                            PLOUTUS_LOGW("[ftdc_md] OnRtnDepthMarketData: null pDepthMarketData");
                            return;
                        }

#ifndef NDEBUG
                        // Debug 构建里抓违反单投递线程的调用：两个线程同时进来，SPSC 队列会被写坏
                        assert(depth_callbacks_.fetch_add(1) == 0 && "OnRtnDepthMarketData called from two threads at once");
                        struct leave_t
                        {
                            std::atomic<int>& count;
                            ~leave_t() { --count; }
                        } leave{ depth_callbacks_ };
#endif

                        const uint64_t now = calendar_time_t::local_time().nano_since_epoch();
                        raw_data_process(*pDepthMarketData);
                        const tick_task_t task{ *pDepthMarketData, now };

                        // 同一合约固定到同一分发线程，保证 tick 按到达顺序送给 receptor。
                        // 合约是定长字段，按字段长度找结尾，柜台填满不带 '\0' 也不越界
                        const std::string_view instrument = ftdc_instrument_view(pDepthMarketData->InstrumentID);
                        const size_t key = dispatch_pool_t::key_of(instrument);
                        if (dispatch_pool_t::try_post(key, task)) return;

                        // 这个分发线程的队列满了：柜台回调线程等空位，不丢 tick，但这期间所有合约都停推
                        warn_queue_full(instrument);
                        const auto blocked_from = std::chrono::steady_clock::now();
                        dispatch_pool_t::post(key, task);
                        const auto blocked = std::chrono::steady_clock::now() - blocked_from;
                        if (blocked >= std::chrono::seconds(1))
                        {
                            PLOUTUS_LOGW("[ftdc_md] md callback thread was blocked {} ms waiting for the dispatch queue of {}",
                                std::chrono::duration_cast<std::chrono::milliseconds>(blocked).count(),
                                instrument);
                        }
                    }

                    // 分发线程上：查这个合约现在的订阅者，转成 market_data_t，按登记顺序推给各 receptor。
                    // 订阅者在这里查而不是在柜台回调线程上查：回调线程只管拷贝入队。先 ACK 后登记，所以 receptor
                    // 仍不会在 ACK 之前收到 tick；退订之后排在队列里的 tick 也不会再推给它。
                    // market_data 每个分发线程一份，反复用；某个 receptor 抛异常只记日志，接着推下一个
                    virtual void handle_task(tick_task_t& task) override final
                    {
                        static thread_local market_data_t market_data;
                        const std::string instrument = ftdc_instrument_str(task.raw.InstrumentID);
                        const auto receptors = find_receptors(instrument);
                        if (receptors.empty()) return;

                        const bool converted = guarded("converting", instrument, [&] {
                            md_data_converter_t convert;
                            convert(market_data, task.raw, task.received_ns);
                        });
                        if (!converted) return;

                        msg_t msg = { msg_t::PUB_MKT, &market_data };
                        for (const auto& receptor : receptors)
                        {
                            guarded("PUB_MKT", instrument, [&] { receptor->recv(msg); });
                        }
                    }

                    // 连上前置：柜台回调线程绑核（失败只告警），然后登录。日志不带经纪商、用户代码。
                    // 登录没成的按 login_retry_policy() 重发（见 login_failed）；每次重连都从头计
                    virtual void OnFrontConnected() override final
                    {
                        if (CPU_COUNT(&host_cpus_) > 0)
                        {
                            const int pinned = pthread_setaffinity_np(pthread_self(), sizeof(host_cpus_), &host_cpus_);
                            if (pinned != 0) PLOUTUS_LOGW("[ftdc_md] cannot pin the md callback thread to its cores: {}", std::strerror(pinned));
                        }

                        PLOUTUS_LOGI("[ftdc_md] front connected server {}", ip_);
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        front_connected_ = true;
                        logged_in_ = false;
                        login_gave_up_ = false;
                        login_failures_ = 0;
                        send_login(lock);
                        cv_.notify_all();   // 订阅线程按新的应答超时 / 重试时间睡
                    }

                    // 断线：记日志，并记下重新登录后要补订。自带重连的 API（CTP、USTP）重连后会再走
                    // OnFrontConnected → 登录，但断线前订上的合约在新连接上不会自己恢复，补订见 OnRspUserLogin。
                    // 包装层的 SPI 能拿到断线通知的转到这里；拿不到的（组播行情等）不调。
                    virtual void OnFrontDisconnected(int nReason) override final
                    {
                        PLOUTUS_LOGW("[ftdc_md] front disconnected server {} reason {}", ip_, nReason);
                        {
                            std::lock_guard<std::recursive_mutex> lock(mutex_);
                            front_connected_ = false;
                            logged_in_ = false;
                            login_in_flight_ = false;
                        }
                        resubscribe_after_login_.store(true);
                        monitor::raise_alert(monitor::severity_t::warning, "md:" + ip_, "md_disconnected",
                            fmt::format("market data front disconnected, waiting for reconnect, reason {}", nReason));
                    }

                    virtual void OnRspUserLogin(md_loginrsp_field_t* pRspUserLogin, md_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                    {
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        const bool ok = (pRspInfo) && (pRspInfo->ErrorID == 0);
                        if (!ok)
                        {
                            login_failed("rejected", pRspInfo ? pRspInfo->ErrorID : -1);
                        }
                        else
                        {
                            if (login_failures_ != 0) PLOUTUS_LOGI("[ftdc_md] logged in server={} after_failures={}", ip_, login_failures_);

                            login_in_flight_ = false;
                            logged_in_ = true;
                            login_failures_ = 0;
                        }

                        if (ok && resubscribe_after_login_.exchange(false))
                        {
                            queue_resubscribe();
                            monitor::raise_alert(monitor::severity_t::info, "md:" + ip_, "md_reconnected", "market data logged in again, resubscribing");
                        }

                        cv_.notify_all();   // 叫醒构造函数；断线后也叫醒订阅线程去补订
                    }

                    md_exchange_imp_t(
                        const std::string& ip,
                        const std::string& broker,
                        const std::string& user,
                        const std::string& password,
                        size_t threads = 0,
                        const std::vector<uint32_t>& host_affinity = {},
                        const std::vector<uint32_t>& worker_affinity = {},
                        create_phost_func_t create_phost_func = &create_default_api)
                          : md_exchange_imp_t(ip, broker, user, password, md_dispatch_options_t{ threads, host_affinity, worker_affinity, 0 }, std::move(create_phost_func))
                    {
                    }

                    md_exchange_imp_t(
                        const std::string& ip,
                        const std::string& broker,
                        const std::string& user,
                        const std::string& password,
                        const md_dispatch_options_t& dispatch,
                        create_phost_func_t create_phost_func = &create_default_api)
                          : ip_(ip)
                    {
                        if (!create_phost_func) throw std::invalid_argument("md_exchange_imp_t: no function to create the md api");

                        host_cpus_ = cpu_set_for(dispatch.host_affinity, true);
                        cpu_set_t worker_cpus = cpu_set_for(dispatch.worker_affinity, false);

                        const bool broker_fits = ploutus::utils::copy_cstr(login_.BrokerID, broker);
                        const bool user_fits = ploutus::utils::copy_cstr(login_.UserID, user);
                        const bool password_fits = ploutus::utils::copy_cstr(login_.Password, password);
                        if (!broker_fits || !user_fits || !password_fits)
                        {
                            PLOUTUS_LOGE("[ftdc_md] broker/user/password too long for the login request, truncated");
                        }

                        phost_ = create_phost_func();
                        if (!phost_)
                        {
                            PLOUTUS_LOGE("[ftdc_md] failed to create the md api serve {}", ip_);
                            throw std::runtime_error("md_exchange_imp_t: failed to create the md api");
                        }

                        phost_->RegisterSpi(this);
                        PLOUTUS_LOGI("[ftdc_md] connect to md serve {}", ip_);
                        phost_->RegisterFront(const_cast<char*>(ip_.c_str()));
                        phost_->Init();

                        // 等登录成功，最多 30 秒。没成的和重连时一样重发（订阅线程还没起，这里自己到点查），重试超限就放弃
                        bool logged_in = false;
                        bool gave_up = false;
                        {
                            std::unique_lock<std::recursive_mutex> lock(mutex_);
                            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                            while (!logged_in_ && !login_gave_up_)
                            {
                                const auto now = std::chrono::steady_clock::now();
                                if (now >= deadline) break;

                                cv_.wait_until(lock, next_login_check(std::min(deadline, now + std::chrono::seconds(1))));
                                retry_login(lock);
                            }
                            logged_in = logged_in_;
                            gave_up = login_gave_up_;
                        }

                        if (!logged_in) abort_login(gave_up ? "md_exchange_imp_t: login failed" : "md_exchange_imp_t: login timeout");

                        // 先起分发线程再起订阅线程：有了订阅才有 tick，tick 到时分发线程已经在了。
                        // 起线程失败（std::system_error）时构造函数抛出去、不会析构，这里把已起的线程和柜台 API 收掉再抛
                        try
                        {
                            const size_t worker_count = ploutus::utils::resolve_worker_count(dispatch.threads);
                            if (dispatch.spin_us < 0 && dispatch.worker_affinity.empty())
                            {
                                PLOUTUS_LOGW("[ftdc_md] md dispatch threads busy-spin but no cores are configured for them: each of the {} threads keeps a core busy",
                                    worker_count);
                            }

                            const cpu_set_t* pin = CPU_COUNT(&worker_cpus) > 0 ? &worker_cpus : nullptr;
                            const int pin_error = dispatch_pool_t::start(worker_count, pin, dispatch.spin_us);
                            if (pin_error != 0) PLOUTUS_LOGW("[ftdc_md] cannot pin md dispatch threads to their cores: {}", std::strerror(pin_error));

                            PLOUTUS_LOGI("[ftdc_md] md dispatch threads={} spin_us={} queue={}", worker_count, dispatch.spin_us, kMdDispatchCapacity);

                            subscribe_thread_running_ = true;
                            subscribe_thread_ = std::thread(&md_exchange_imp_t::subscribe_thread_loop, this);
                        }
                        catch (const std::exception& e)
                        {
                            PLOUTUS_LOGE("[ftdc_md] cannot start md threads server={}: {}", ip_, e.what());
                            shutdown();
                            throw;
                        }
                    }

                    ~md_exchange_imp_t()
                    {
                        shutdown();
                    }

                    // 停推行情：停订阅线程，Release 柜台 API（它的回调线程随之退出），再停分发线程，队列里还没推的 tick 丢弃。
                    // 幂等；不得在柜台回调线程或分发线程上调用。之后的订阅请求忽略。
                    void shutdown()
                    {
                        if (shut_down_.exchange(true)) return;

                        // 持锁改标志：订阅线程要么还没进 wait（会看到标志），要么在 wait 里（被叫醒）。
                        // 拿到锁也说明手上持锁的退订已做完，之后的退订都会看到 shut_down_，不再碰 API
                        {
                            std::lock_guard<std::recursive_mutex> lock(mutex_);
                            subscribe_thread_running_ = false;
                        }
                        cv_.notify_all();
                        if (subscribe_thread_.joinable()) subscribe_thread_.join();

                        if (phost_)
                        {
                            phost_->Release();
                            phost_ = nullptr;
                        }

                        dispatch_pool_t::stop();
                        PLOUTUS_LOGI("[ftdc_md] shutdown server={}", ip_);
                    }

                    void send(const msg_t& msg, const std::shared_ptr<receptor_i>& receptor)
                    {
                        if (shut_down_)
                        {
                            PLOUTUS_LOGW("[ftdc_md] request ignored after shutdown type={}", msg.type);
                            return;
                        }

                        switch (msg.type)
                        {
                            case msg_t::SUB_MKT:
                                subscribe(*static_cast<const subscription_t*>(msg.buf), receptor);
                                break;

                            case msg_t::UNS_MKT:
                                unsubscribe(*static_cast<const unsubscription_t*>(msg.buf), receptor);
                                break;

                            default:
                                PLOUTUS_LOGE("[ftdc_md] Unknown type={}", msg.type);
                                break;
                        }
                    }

                protected:
                    // 登录重试：没成（请求没发出去、被拒、answer_timeout 内没应答）时重发，最多重试 max_retries 次，
                    // 间隔从 first_delay 起翻倍（默认 2、4、8 秒）；再失败就放弃，等下次重连
                    struct login_retry_policy_t
                    {
                        unsigned max_retries = 3;
                        std::chrono::milliseconds first_delay{ 2000 };
                        std::chrono::milliseconds answer_timeout{ 10000 };
                    };

                    // 只在没登录上时读，不在行情路径上；测试里改短
                    virtual login_retry_policy_t login_retry_policy() const
                    {
                        return {};
                    }

                private:
                    virtual void raw_data_process(md_data_field_t& raw)
                    {
                        // debug
                    }

                    // 登录没成：Release 柜台 API 后抛异常。调用时不能持 mutex_：Release 要等回调线程退出，回调可能正等这把锁
                    [[noreturn]] void abort_login(const char* reason)
                    {
                        PLOUTUS_LOGE("[ftdc_md] {} server={}", reason, ip_);
                        if (phost_)
                        {
                            phost_->Release();
                            phost_ = nullptr;
                        }
                        throw std::runtime_error(reason);
                    }

                    void subscribe(const subscription_t& subscription, const std::shared_ptr<receptor_i>& receptor)
                    {
                        const std::string& instrmt = subscription.name();
                        PLOUTUS_LOGD("[ftdc_md] subscribe contract {}", instrmt);

                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        // 补订还没回音的合约不算「已订上」：补订可能失败，跟着应答一起 ACK
                        const bool resubscribe_pending = resubscribe_.count(instrmt) != 0 || resubscribing_.count(instrmt) != 0;
                        if (subscribed_.count(instrmt) != 0 && !resubscribe_pending)
                        {
                            acking_.emplace(instrmt, receptor);
                            lock.unlock();
                            accept_subscriptions(instrmt, { receptor });
                            return;
                        }

                        if (subscribing_.count(instrmt) != 0 || resubscribe_pending)
                        {
                            // 已发出（或待补订）、在等应答：应答到了一起 ACK
                            subscribing_.emplace(instrmt, receptor);
                            return;
                        }

                        // 交给订阅线程发；同一合约排了几个 receptor 也只发一次（见 send_subscriptions）
                        to_subscribe_.emplace(instrmt, receptor);
                        if (to_subscribe_.size() >= kSubscribeBatch) cv_.notify_one();
                    }

                    void unsubscribe(const unsubscription_t&, const std::shared_ptr<receptor_i>& receptor)
                    {
                        bool complete = true;
                        {
                            std::lock_guard<std::recursive_mutex> lock(mutex_);
                            std::set<std::string> unused_contracts;
                            unregister_receptor(receptor, unused_contracts);

                            // 应答已到、正在回 ACK 还没登记的（在 ACK 里退订）：不再登记，没别人要的合约也退掉
                            std::set<std::string> dropped;
                            for (auto it = acking_.begin(); it != acking_.end(); )
                            {
                                if (it->second == receptor)
                                {
                                    dropped.insert(it->first);
                                    it = acking_.erase(it);
                                }
                                else
                                {
                                    ++it;
                                }
                            }

                            for (const auto& contract : dropped)
                            {
                                if (find_receptors(contract).empty()) unused_contracts.insert(contract);
                            }

                            // 别人还在等 ACK、等应答或排着的合约不退；这个 receptor 自己还在等应答的，就退不干净
                            for (const auto& entry : acking_)
                            {
                                unused_contracts.erase(entry.first);
                            }

                            for (const auto& entry : subscribing_)
                            {
                                if (entry.second == receptor) complete = false;
                                unused_contracts.erase(entry.first);
                            }

                            for (auto it = to_subscribe_.begin(); it != to_subscribe_.end(); )
                            {
                                if (it->second == receptor)
                                {
                                    it = to_subscribe_.erase(it);
                                }
                                else
                                {
                                    unused_contracts.erase(it->first);
                                    ++it;
                                }
                            }

                            if (!unused_contracts.empty())
                            {
                                std::vector<char*> raw_instrs;
                                raw_instrs.reserve(unused_contracts.size());
                                for (const auto& instr : unused_contracts)
                                {
                                    subscribed_.erase(instr);
                                    resubscribe_.erase(instr);
                                    resubscribing_.erase(instr);
                                    resubscribe_failed_.erase(instr);
                                    PLOUTUS_LOGI("[ftdc_md] Send unsubscription of instrument={}", instr);
                                    raw_instrs.push_back(const_cast<char*>(instr.c_str()));
                                }

                                // 持锁调：shutdown 拿到锁后就 Release，已经 shutdown 的不发
                                if (!shut_down_)
                                {
                                    const int rc = phost_->UnSubscribeMarketData(raw_instrs.data(), static_cast<int>(raw_instrs.size()));
                                    if (rc != 0)
                                    {
                                        PLOUTUS_LOGE("[ftdc_md] unsubscription not sent rc={} size={}", rc, raw_instrs.size());
                                    }
                                }
                            }
                        }

                        if (!complete) PLOUTUS_LOGW("[ftdc_md] The receptor cannot be fully unsubscribed because it is waiting for some subscription response");

                        unsubscription_result_t result;
                        result.set_is_complete(complete);
                        msg_t msg = { msg_t::AKU_MKT, &result };
                        receptor->recv(msg);
                    }

                    // 订阅成功：逐个回 ACK 再登记（先 ACK 后登记，receptor 不会在 ACK 之前收到 tick）。
                    // 调用前已在锁里把 (合约, receptor) 放进 acking_；ACK 前后在锁里核对，期间退订了的不回、不登记
                    void accept_subscriptions(const std::string& instrument, const std::vector<std::shared_ptr<receptor_i>>& receptors)
                    {
                        subscription_result_t sub_result;
                        sub_result.set_name(instrument);
                        sub_result.set_is_accept(true);
                        msg_t msg = { msg_t::ACK_MKT, &sub_result };
                        for (const auto& receptor : receptors)
                        {
                            if (!still_acking(instrument, receptor, false)) continue;

                            // ACK 里抛异常也照常登记：柜台确实订上了，receptor 被告知的也是订上
                            guarded("ACK_MKT", instrument, [&] { receptor->recv(msg); });
                            still_acking(instrument, receptor, true);
                        }
                    }

                    // acking_ 里还有这一条时返回 true；take 为真时顺手摘掉并登记
                    bool still_acking(const std::string& instrument, const std::shared_ptr<receptor_i>& receptor, bool take)
                    {
                        std::lock_guard<std::recursive_mutex> lock(mutex_);
                        const auto range = acking_.equal_range(instrument);
                        for (auto it = range.first; it != range.second; ++it)
                        {
                            if (it->second == receptor)
                            {
                                if (take)
                                {
                                    acking_.erase(it);
                                    register_receptor(instrument, receptor);
                                }
                                return true;
                            }
                        }
                        return false;
                    }

                    // 订阅失败：逐个回拒绝。不持锁，receptor 在 ACK 里重订会排进「待订阅」，下一轮发给柜台
                    void reject_subscriptions(const std::string& instrument, const std::vector<std::shared_ptr<receptor_i>>& receptors)
                    {
                        subscription_result_t sub_result;
                        sub_result.set_name(instrument);
                        sub_result.set_is_accept(false);
                        msg_t msg = { msg_t::ACK_MKT, &sub_result };
                        for (const auto& receptor : receptors)
                        {
                            guarded("ACK_MKT", instrument, [&] { receptor->recv(msg); });
                        }
                    }

                    // 在柜台回调线程、分发线程上回调 receptor 时用：异常记 ERROR（带合约）后吞掉。
                    // 这两种线程上没人接异常，漏出去进程直接 terminate，所有策略和柜台连接一起没了。
                    // @param what 在做什么，写进日志
                    // @param instrument 合约，写进日志
                    // @param func 要执行的回调
                    // @return 没抛异常为 true
                    template <typename func_t>
                    static bool guarded(const char* what, std::string_view instrument, func_t&& func)
                    {
                        try
                        {
                            func();
                            return true;
                        }
                        catch (const std::exception& e)
                        {
                            PLOUTUS_LOGE("[ftdc_md] {} of {} threw: {}", what, instrument, e.what());
                        }
                        catch (...)
                        {
                            PLOUTUS_LOGE("[ftdc_md] {} of {} threw a non-std exception", what, instrument);
                        }

                        return false;
                    }

                    // 分发队列满、柜台回调线程要阻塞时告警：每秒最多一条，带上次告警以来满了几次
                    void warn_queue_full(std::string_view instrument)
                    {
                        const uint64_t times = queue_full_count_.fetch_add(1) + 1;
                        const auto now = std::chrono::steady_clock::now().time_since_epoch();
                        const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
                        int64_t last_ms = last_queue_full_warn_ms_.load();
                        if (last_ms != 0 && now_ms - last_ms < 1000) return;

                        if (!last_queue_full_warn_ms_.compare_exchange_strong(last_ms, now_ms)) return;

                        queue_full_count_.fetch_sub(times);
                        PLOUTUS_LOGW("[ftdc_md] dispatch queue full at {}, md callback thread blocks until a receptor catches up ({} time(s) since the last warning)",
                            instrument,
                            times);
                    }

                    // 绑核。配置了就用配置的核（超出 CPU_SETSIZE 或机器核数的记 ERROR 后跳过）；没配或配的都不能用时，
                    // 从当前线程可用的核里分：柜台回调线程（host）独占第一个核，分发线程用其余的核；只有一个核时都用它。
                    // 返回空集表示不绑核
                    static cpu_set_t cpu_set_for(const std::vector<uint32_t>& affinity, bool host)
                    {
                        const char* who = host ? "callback" : "dispatch";
                        cpu_set_t cpus;
                        CPU_ZERO(&cpus);
                        const long cores = sysconf(_SC_NPROCESSORS_CONF);
                        for (const auto cpu : affinity)
                        {
                            if (cpu < CPU_SETSIZE && (cores <= 0 || cpu < static_cast<uint64_t>(cores)))
                            {
                                CPU_SET(cpu, &cpus);
                            }
                            else
                            {
                                PLOUTUS_LOGE("[ftdc_md] {} thread core {} does not exist on this machine (cores={}), ignored", who, cpu, cores);
                            }
                        }

                        if (CPU_COUNT(&cpus) > 0) return cpus;

                        if (!affinity.empty()) PLOUTUS_LOGW("[ftdc_md] none of the configured {} thread cores exists, picking cores automatically", who);

                        const int rc = pthread_getaffinity_np(pthread_self(), sizeof(cpus), &cpus);
                        if (rc != 0)
                        {
                            PLOUTUS_LOGW("[ftdc_md] cannot read the cores of this thread, {} thread not pinned: {}", who, std::strerror(rc));
                            CPU_ZERO(&cpus);
                            return cpus;
                        }

                        if (CPU_COUNT(&cpus) <= 1) return cpus;

                        for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
                        {
                            if (!CPU_ISSET(cpu, &cpus)) continue;

                            if (host)
                            {
                                CPU_ZERO(&cpus);
                                CPU_SET(cpu, &cpus);
                            }
                            else
                            {
                                CPU_CLR(cpu, &cpus);
                            }
                            break;
                        }
                        return cpus;
                    }

                    // 订阅线程：每秒醒一次（登录重试到点时提前醒），或待订阅攒够一批、登录有结果时被叫醒；
                    // 登录没成的到点重发登录，再补订、发新订阅
                    void subscribe_thread_loop()
                    {
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        while (subscribe_thread_running_)
                        {
                            cv_.wait_until(lock, next_login_check(std::chrono::steady_clock::now() + std::chrono::seconds(1)));
                            if (!subscribe_thread_running_) break;

                            retry_login(lock);
                            send_resubscriptions(lock);
                            send_subscriptions(lock);
                        }
                    }

                    // 持 mutex_ 调：发登录请求。状态先改好，放锁调柜台（有的包装层在 ReqUserLogin 里就同步回应答，应答要拿这把锁）。
                    // 没发出去（断线中、流控）的按登录失败处理
                    void send_login(std::unique_lock<std::recursive_mutex>& lock)
                    {
                        login_in_flight_ = true;
                        login_sent_at_ = std::chrono::steady_clock::now();
                        lock.unlock();
                        const int rc = phost_->ReqUserLogin(&login_, 0);
                        lock.lock();
                        if (rc != 0) login_failed("not_sent", rc);
                    }

                    // 持 mutex_ 调：记一次登录失败。cause：rejected（被拒，code 为 ErrorID）、not_sent（请求没发出去，code 为返回码）、
                    // no_answer（answer_timeout 内没应答，code 为 0）。重试没超过 max_retries 次的排下一次重发，间隔翻倍；
                    // 超过的放弃：这条连接上不再重发，报 md_login_gave_up，等柜台 API 重连后 OnFrontConnected 从头再来，或人工重启
                    void login_failed(const char* cause, const int code)
                    {
                        if (login_gave_up_) return;   // 放弃后才到的迟到应答不再计数、不再告警

                        login_in_flight_ = false;
                        logged_in_ = false;
                        ++login_failures_;
                        cv_.notify_all();   // 叫醒构造函数看结果、订阅线程按新的重试时间睡
                        const login_retry_policy_t policy = login_retry_policy();
                        if (login_failures_ > policy.max_retries)
                        {
                            login_gave_up_ = true;
                            PLOUTUS_LOGE("[ftdc_md] login gave up server={} cause={} code={} attempts={}", ip_, cause, code, login_failures_);
                            monitor::raise_alert(monitor::severity_t::critical, "md:" + ip_, "md_login_gave_up",
                                fmt::format("market data login gave up, no ticks until reconnect or restart cause={} code={} attempts={}", cause, code,
                                    login_failures_));
                            return;
                        }

                        const auto delay = policy.first_delay * (1u << (login_failures_ - 1));
                        next_login_attempt_ = std::chrono::steady_clock::now() + delay;
                        PLOUTUS_LOGE("[ftdc_md] login failed server={} cause={} code={} failures={} retry_in_ms={}", ip_, cause, code, login_failures_,
                            delay.count());
                        monitor::raise_alert(monitor::severity_t::critical, "md:" + ip_, "md_login_failed",
                            fmt::format("market data login failed, no ticks until logged in cause={} code={} retry_in_ms={}", cause, code, delay.count()));
                    }

                    // 持 mutex_ 调：下一次要看登录的时间（到点重发，或查应答超时），不用看或比 fallback 晚的返回 fallback
                    std::chrono::steady_clock::time_point next_login_check(const std::chrono::steady_clock::time_point fallback) const
                    {
                        if (!front_connected_ || logged_in_ || login_gave_up_) return fallback;

                        const auto due = login_in_flight_ ? login_sent_at_ + login_retry_policy().answer_timeout : next_login_attempt_;
                        return std::min(fallback, due);
                    }

                    // 持 mutex_ 调（订阅线程，构造函数等登录时也调）：连着前置却没登录上、还没放弃的，到了重试时间就重发登录；
                    // 登录请求发出后 answer_timeout 内没应答也算失败。断线中不发，等柜台 API 重连后 OnFrontConnected 再登录
                    void retry_login(std::unique_lock<std::recursive_mutex>& lock)
                    {
                        if (!front_connected_ || logged_in_ || login_gave_up_) return;

                        const auto now = std::chrono::steady_clock::now();
                        if (login_in_flight_)
                        {
                            if (now - login_sent_at_ >= login_retry_policy().answer_timeout) login_failed("no_answer", 0);

                            return;
                        }

                        if (now < next_login_attempt_) return;

                        PLOUTUS_LOGW("[ftdc_md] retry login server={} failures={}", ip_, login_failures_);
                        send_login(lock);
                    }

                    // 订阅线程上调（持 mutex_）：待订阅的合约每批最多 kSubscribeBatch 个发出去，转入「订阅中」。
                    // 同一合约排了几个 receptor 只发一次，应答到了一起 ACK
                    void send_subscriptions(std::unique_lock<std::recursive_mutex>& lock)
                    {
                        while (subscribe_thread_running_ && !to_subscribe_.empty())
                        {
                            std::vector<std::string> batch;
                            while (!to_subscribe_.empty() && batch.size() < kSubscribeBatch)
                            {
                                const auto range = to_subscribe_.equal_range(to_subscribe_.begin()->first);
                                batch.push_back(range.first->first);
                                subscribing_.insert(range.first, range.second);
                                to_subscribe_.erase(range.first, range.second);
                            }

                            subscribe_batch(lock, batch, "subscription");
                        }
                    }

                    // 断线后重新登录时调（持 mutex_）：断线前已订上的、发出去还没回音的、上次补订失败的合约
                    // 都交给订阅线程重发。已订上的补订成功只记日志，不再给 receptor 回 ACK；还在等回音的照常在应答里 ACK。
                    // 旧连接上还没回音的补订作废，重新算
                    void queue_resubscribe()
                    {
                        resubscribing_.clear();
                        resubscribe_.insert(subscribed_.begin(), subscribed_.end());
                        resubscribe_.insert(resubscribe_failed_.begin(), resubscribe_failed_.end());
                        for (const auto& entry : subscribing_)
                        {
                            resubscribe_.insert(entry.first);
                        }
                        PLOUTUS_LOGW("[ftdc_md] logged in again after disconnect, resubscribe contracts={}", resubscribe_.size());
                    }

                    // 订阅线程上调（持 mutex_）：待补订的合约每批最多 kSubscribeBatch 个重发
                    void send_resubscriptions(std::unique_lock<std::recursive_mutex>& lock)
                    {
                        while (subscribe_thread_running_ && !resubscribe_.empty())
                        {
                            std::vector<std::string> batch;
                            while (!resubscribe_.empty() && batch.size() < kSubscribeBatch)
                            {
                                auto first = resubscribe_.begin();
                                resubscribing_.insert(*first);
                                batch.push_back(*first);
                                resubscribe_.erase(first);
                            }

                            subscribe_batch(lock, batch, "resubscription");
                        }
                    }

                    // 发一批订阅。状态在调用前已改好，放锁调柜台：有的包装层在 SubscribeMarketData 里就同步回应答，
                    // 应答回 ACK 时不该还持着锁。交给柜台的是 batch 里的拷贝，应答删「订阅中」的条目不影响它
                    void subscribe_batch(std::unique_lock<std::recursive_mutex>& lock, const std::vector<std::string>& batch, const char* what)
                    {
                        std::vector<char*> raw_instrs;
                        raw_instrs.reserve(batch.size());
                        for (const auto& contract : batch)
                        {
                            raw_instrs.push_back(const_cast<char*>(contract.c_str()));
                        }

                        PLOUTUS_LOGI("[ftdc_md] Send {} of instrument size={}", what, batch.size());
                        lock.unlock();
                        const int rc = phost_->SubscribeMarketData(raw_instrs.data(), static_cast<int>(raw_instrs.size()));
                        lock.lock();
                        if (rc != 0)
                        {
                            // 多半是断线中：这批留在「订阅中」/「补订中」，重新登录后补订
                            PLOUTUS_LOGE("[ftdc_md] {} not sent rc={} size={}", what, rc, batch.size());
                        }
                    }

                private:
                    md_api_t* phost_ = nullptr;                // 柜台行情 API
                    std::string ip_;                           // 前置地址（RegisterFront 要求一直有效）
                    md_loginreq_field_t login_{};              // 登录请求；重连后 OnFrontConnected 再用它登录
                    cpu_set_t host_cpus_;                      // 柜台回调线程绑的核（OnFrontConnected 里设）；空集不绑
                    std::recursive_mutex mutex_;               // 订阅状态。回 ACK、调 SubscribeMarketData 时不持锁；可重入是为了 ACK 嵌在别的持锁调用里的情况
                    std::condition_variable_any cv_;           // 登录应答、待订阅攒够一批、关停时叫醒
                    std::atomic<bool> resubscribe_after_login_{ false };  // 断过线：下次登录成功后补订
                    // 登录状态（持 mutex_ 读写）：连着前置却没登录上时按 login_retry_policy() 重发
                    bool front_connected_ = false;             // 前置连着（OnFrontConnected 之后、OnFrontDisconnected 之前）
                    bool logged_in_ = false;                   // 当前连接上已登录成功
                    bool login_in_flight_ = false;             // 登录请求已发出、还没应答
                    bool login_gave_up_ = false;               // 当前连接上重试超限、不再重发
                    unsigned login_failures_ = 0;              // 当前连接上连续失败的登录次数
                    std::chrono::steady_clock::time_point login_sent_at_{};       // 最近一次登录请求发出的时间
                    std::chrono::steady_clock::time_point next_login_attempt_{};  // 下一次重发登录的时间
                    std::atomic<bool> subscribe_thread_running_{ false }; // 持 mutex_ 改
                    std::atomic<bool> shut_down_{ false };                // 见 shutdown()
                    std::atomic<uint64_t> queue_full_count_{ 0 };         // 上次告警以来分发队列满的次数
                    std::atomic<int64_t> last_queue_full_warn_ms_{ 0 };   // 上次「分发队列满」告警的时间（steady_clock 毫秒）
                    std::atomic<int> depth_callbacks_{ 0 };    // 正在 OnRtnDepthMarketData 里的线程数，只在 Debug 构建里检查（应当最多 1 个）
                    std::thread subscribe_thread_;             // 订阅线程：发订阅、补订
                    std::set<std::string> subscribed_;         // 已订上的合约
                    std::set<std::string> resubscribe_;        // 断线重连后待补订的合约（订阅线程去发）
                    std::set<std::string> resubscribing_;      // 已补订、等应答的合约
                    std::set<std::string> resubscribe_failed_; // 补订失败的合约：receptor 还登记着、柜台没订上；有人再订或重新登录时重发
                    std::multimap<std::string, std::shared_ptr<receptor_i>> to_subscribe_;  // 待订阅：合约 → receptor（订阅线程去发）
                    std::multimap<std::string, std::shared_ptr<receptor_i>> subscribing_;   // 已发出、等应答：合约 → receptor
                    std::multimap<std::string, std::shared_ptr<receptor_i>> acking_;        // 已订上、正在回 ACK、回完再登记：合约 → receptor
            };
        }
    }
}
#endif
