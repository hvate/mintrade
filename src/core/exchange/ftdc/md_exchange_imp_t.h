/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_imp_t — CTP/FTDC 行情 SPI 模板：深度快照 → protobuf market_data_t → md_monitor 分发。
 *
 * md_traits 将 CTP 字段映射为 contract/bid/ask/成交量等；线程池异步 push 至各 SUB_SYM receptor。
 */
#ifndef __PLOUTUS_EXCHANGE_FTDC_MD_EXCHANGE_IMP_T__
#define __PLOUTUS_EXCHANGE_FTDC_MD_EXCHANGE_IMP_T__

#include "os/string_s.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/obj_pool.h"
#include "ploutus/protobuf/msg_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/exchange/md_monitor_t.h"
#include "ploutus/utils/dist_thread_pool.h"

#include <map>
#include <set>
#include <mutex>
#include <atomic>
#include <chrono>
#include <vector>
#include <thread>
#include <cassert>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <functional>
#include <condition_variable>
#include <cstring>
#include <string_view>

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            using ploutus::i::receptor_i;
            using ploutus::protobuf::msg_t;
            using ploutus::utils::obj_pool;
            using ploutus::time::calendar_time_t;
            using ploutus::exchange::md_monitor_t;
            using ploutus::utils::dist_thread_pool;
            using ploutus::protobuf::market_data_t;
            using ploutus::protobuf::subscription_t;
            using ploutus::protobuf::unsubscription_t;
            using ploutus::protobuf::subscription_result_t;
            using ploutus::protobuf::unsubscription_result_t;

            // CTP-style fixed fields: avoid snprintf -Wformat-truncation on char[9].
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

            template<typename md_data_field_t>
            struct md_traits
            {
                static std::string to_date(const md_data_field_t& data)
                {
                    if (strcmp(data.ActionDay, "") == 0)
                    {
                        return calendar_time_t::local_time().date_str();
                    }

                    return sizeof(data.ActionDay) == 8 ? std::string(data.ActionDay, data.ActionDay + 8) : std::string(data.ActionDay);
                }

                static std::string to_time(const md_data_field_t& data)
                {
                    std::ostringstream oss;
                    std::string time = sizeof(data.UpdateTime) == 8 ? std::string(data.UpdateTime, data.UpdateTime + 8) : std::string(data.UpdateTime);
                    oss << time
                    << '.'
                    << std::setfill('0') << std::setw(3)
                    << static_cast<uint16_t>(data.UpdateMillisec);
                    return oss.str();
                }
            };

            template<typename md_data_field_t>
            struct md_day_traits
            {
                static std::string to_trade_day(const md_data_field_t& data)
                {
                    return data.TradingDay;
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

                        if (to.bid_size() > 1)
                        {
                            to.clear_bid();
                        }

                        auto bid = to.bid_size() > 0 ? to.mutable_bid(0) : to.add_bid();
                        bid->set_price(from.BidPrice1);
                        bid->set_volume(from.BidVolume1);

                        if (to.ask_size() > 1)
                        {
                            to.clear_ask();
                        }

                        auto ask = to.ask_size() > 0 ? to.mutable_ask(0) : to.add_ask();
                        ask->set_price(from.AskPrice1);
                        ask->set_volume(from.AskVolume1);
                        to.set_tradingday(md_day_traits<md_data_field_t>::to_trade_day(from));
                    }
            };

            template<typename md_data_field_t>
            struct to_l5_market_data_t : public to_core_market_data_t<md_data_field_t>
            {
                public:
                    void operator() (market_data_t& to, const md_data_field_t& from, uint64_t nano_since_epoch)
                    {
                        to_core_market_data_t<md_data_field_t>::operator()(to, from, nano_since_epoch);
                        auto bid1 = to.bid_size() > 1 ? to.mutable_bid(1) : to.add_bid();
                        auto ask1 = to.ask_size() > 1 ? to.mutable_ask(1) : to.add_ask();
                        bid1->set_price(from.BidPrice[1]);
                        bid1->set_volume(from.BidVolume[1]);
                        ask1->set_price(from.AskPrice[1]);
                        ask1->set_volume(from.AskVolume[1]);

                        auto bid2 = to.bid_size() > 2 ? to.mutable_bid(2) : to.add_bid();
                        auto ask2 = to.ask_size() > 2 ? to.mutable_ask(2) : to.add_ask();
                        bid2->set_price(from.BidPrice[2]);
                        bid2->set_volume(from.BidVolume[2]);
                        ask2->set_price(from.AskPrice[2]);
                        ask2->set_volume(from.AskVolume[2]);

                        auto bid3 = to.bid_size() > 3 ? to.mutable_bid(3) : to.add_bid();
                        auto ask3 = to.ask_size() > 3 ? to.mutable_ask(3) : to.add_ask();
                        bid3->set_price(from.BidPrice[3]);
                        bid3->set_volume(from.BidVolume[3]);
                        ask3->set_price(from.AskPrice[3]);
                        ask3->set_volume(from.AskVolume[3]);

                        auto bid4 = to.bid_size() > 4 ? to.mutable_bid(4) : to.add_bid();
                        auto ask4 = to.ask_size() > 4 ? to.mutable_ask(4) : to.add_ask();
                        bid4->set_price(from.BidPrice[4]);
                        bid4->set_volume(from.BidVolume[4]);
                        ask4->set_price(from.AskPrice[4]);
                        ask4->set_volume(from.AskVolume[4]);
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
                public dist_thread_pool<std::pair<std::pair<md_data_field_t, uint64_t>, std::shared_ptr<receptor_i>>>,
                private md_monitor_t
            {
                private:
                    typedef std::function<md_api_t*()> create_phost_func_t;
                    typedef dist_thread_pool<std::pair<std::pair<md_data_field_t, uint64_t>, std::shared_ptr<receptor_i>>> thread_pool_t;

                    static md_api_t* _create_phost()
                    {
                        return md_api_t::CreateFtdcMdApi();
                    }

                public:
                    virtual void OnRspSubMarketData(md_instr_field_t* pSpecificInstrument, md_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                    {
                        PLOUTUS_LOGI("[ftdc_md] On submarketdate isLast {} requestID {}", bIsLast, nRequestID);
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        if (!pSpecificInstrument)
                        {
                            if (pRspInfo && pRspInfo->ErrorID != 0)
                            {
                                subscription_result_t sub_result;
                                sub_result.set_is_accept(false);
                                msg_t msg = { msg_t::ACK_MKT, &sub_result };

                                for (auto it = subscribing_.begin(); it != subscribing_.end(); )
                                {
                                    sub_result.set_name(it->first);
                                    it->second->recv(msg);
                                    it = subscribing_.erase(it);
                                }
                                PLOUTUS_LOGE("[ftdc_md] OnRspSubMarketData: null instrument, fail all pending (ErrorID={} {})",
                                pRspInfo ? pRspInfo->ErrorID : -1,
                                pRspInfo ? pRspInfo->ErrorMsg : "");
                                if (!resubscribing_.empty())
                                {
                                    PLOUTUS_LOGE("[ftdc_md] resubscription failed contracts={}", resubscribing_.size());
                                    resubscribing_.clear();
                                }
                            }
                            else
                            {
                                PLOUTUS_LOGW("[ftdc_md] OnRspSubMarketData: null instrument, requestID={}", nRequestID);
                            }
                            return;
                        }
                    
                        subscription_result_t sub_result;
                        sub_result.set_name(pSpecificInstrument->InstrumentID);
                        sub_result.set_is_accept(true);
                        msg_t msg = { msg_t::ACK_MKT, &sub_result };
                        auto range = subscribing_.equal_range(pSpecificInstrument->InstrumentID);
                        const bool resubscribed = resubscribing_.erase(pSpecificInstrument->InstrumentID) != 0;

                        if (pRspInfo && pRspInfo->ErrorID != 0)
                        {
                            PLOUTUS_LOGE("[ftdc_md] Subscription of {} failed: Error Code - {} Error Message - {}",
                            pSpecificInstrument->InstrumentID,
                            pRspInfo->ErrorID,
                            pRspInfo->ErrorMsg);
                            if (resubscribed && range.first == range.second)
                            {
                                PLOUTUS_LOGE("[ftdc_md] Resubscription of {} after reconnect failed, no ticks for it until the next login",
                                    pSpecificInstrument->InstrumentID);
                            }
                            sub_result.set_is_accept(false);

                            for (auto it = range.first; it != range.second; ++it)
                            {
                                it->second->recv(msg);
                            }
                        }
                        else
                        {
                            if (range.first != range.second)
                            {
                                subscribed_.insert(range.first->first);
                                PLOUTUS_LOGI("[ftdc_md] Subscription of {} succeeded", pSpecificInstrument->InstrumentID);
                            }
                            else if (resubscribed)
                            {
                                // 断线前已订上的合约：receptor 早已 ACK 并登记，补订成功只记日志
                                PLOUTUS_LOGI("[ftdc_md] Resubscription of {} succeeded", pSpecificInstrument->InstrumentID);
                            }
                            else
                            {
                                PLOUTUS_LOGW("[ftdc_md] Subscription of {} duplicated and discarded", pSpecificInstrument->InstrumentID);
                            }

                            for (auto it = range.first; it != range.second; ++it)
                            {
                                it->second->recv(msg);
                                register_receptor(it->first, it->second);
                            }
                        }

                        subscribing_.erase(range.first, range.second);
                    }

                    virtual void OnRtnDepthMarketData(md_data_field_t* pDepthMarketData) override final
                    {
                        if (!pDepthMarketData)
                        {
                            PLOUTUS_LOGW("[ftdc_md] OnRtnDepthMarketData: null pDepthMarketData");
                            return;
                        }

                        auto now = calendar_time_t::local_time().nano_since_epoch();
                        raw_data_process(*pDepthMarketData);
                        // 同一合约固定到同一 worker，保证 tick 按到达顺序送给 receptor。
                        const char* instrument = pDepthMarketData->InstrumentID;
                        const size_t key = thread_pool_t::key_of(
                            std::string_view(instrument, strnlen(instrument, sizeof(pDepthMarketData->InstrumentID))));
                        for (auto receptor: find_receptors(instrument))
                        {
                            thread_pool_t::notify_task(key, std::make_pair(std::make_pair(*pDepthMarketData, now), receptor));
                        }
                    }
                
                    virtual void handle_task(std::pair<std::pair<md_data_field_t, uint64_t>, std::shared_ptr<receptor_i>> context) override final
                    {
                        auto& receptor = context.second;
                        auto& raw = context.first.first;
                        auto& now = context.first.second;

                        static md_data_converter_t converter;
                        static thread_local market_data_t market_data;

                        converter(market_data, raw, now);

                        msg_t msg = { msg_t::PUB_MKT, &market_data };
                        receptor->recv(msg);
                    }

                    virtual void OnFrontConnected() override final
                    {
                        pthread_setaffinity_np(pthread_self(), sizeof(host_cpus_), &host_cpus_);
                        PLOUTUS_LOGI("[ftdc_md] Server is connected - login (broker & user): {} & {}", login_.BrokerID, login_.UserID);
                        const int rc = phost_->ReqUserLogin(&login_, 0);
                        if (rc != 0)
                        {
                            PLOUTUS_LOGE("[ftdc_md] login request not sent rc={}", rc);
                        }
                    }

                    // 断线：记日志，并记下重新登录后要补订。自带重连的 API（CTP、USTP）重连后会再走
                    // OnFrontConnected → 登录，但断线前订上的合约在新连接上不会自己恢复，补订见 OnRspUserLogin。
                    // 包装层的 SPI 能拿到断线通知的转到这里；拿不到的（组播行情等）不调。
                    virtual void OnFrontDisconnected(int nReason) override final
                    {
                        PLOUTUS_LOGW("[ftdc_md] front disconnected server={} reason={}", ip_.c_str(), nReason);
                        resubscribe_after_login_.store(true);
                    }
                
                    virtual void OnRspUserLogin(md_loginrsp_field_t* pRspUserLogin, md_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                    {
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        const bool ok = (pRspInfo) && (pRspInfo->ErrorID == 0);
                        cmd_success_.store(ok);
                        login_finished_.store(true);

                        if (!ok)
                        {
                            PLOUTUS_LOGE("[ftdc_md] Loggin Failed: Error Code - {}", pRspInfo ? pRspInfo->ErrorID : -1);
                        }
                        else if (resubscribe_after_login_.exchange(false))
                        {
                            queue_resubscribe();
                        }

                        cmd_cv_.notify_all();   // 也叫醒订阅线程去补订
                    }

                    md_exchange_imp_t(
                        const std::string& ip,
                        const std::string& broker,
                        const std::string& user,
                        const std::string& password,
                        const size_t& threads = 0,
                        std::vector<uint32_t> host_affinity = {},
                        std::vector<uint32_t> worker_affinity = {},
                        create_phost_func_t create_phost_func = &_create_phost)
                          : ip_(ip),
                            cmd_success_(false),
                            login_finished_(false),
                            subscribe_thread_running_(false)
                    {
                        host_cpus_ = do_get_host_cpu_set(host_affinity);
                        auto worker_cpus = do_get_worker_cpu_set(worker_affinity);

                        strcpy_s(login_.UserID, user.c_str());
                        strcpy_s(login_.BrokerID, broker.c_str());
                        strcpy_s(login_.Password, password.c_str());

                        phost_ = create_phost_func();
                        phost_->RegisterSpi(this);
                        PLOUTUS_LOGI("[ftdc_md] Connect to MD server={}", ip_.c_str());
                        phost_->RegisterFront(const_cast<char*>(ip_.c_str()));
                        cmd_success_ = false;
                        phost_->Init();

                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        if (!cmd_cv_.wait_for(lock, std::chrono::seconds(30), [this] { return login_finished_.load(); }))
                        {
                            if (phost_) 
                            {
                                phost_->Release();
                                phost_ = nullptr;
                            }

                            throw std::runtime_error("md_exchange_imp_t: login timeout");
                        }

                        if (!cmd_success_.load())
                        {
                            PLOUTUS_LOGE("[ftdc_md] MD login failed");
                            if (phost_) {
                                phost_->Release();
                                phost_ = nullptr;
                            }
                            throw std::runtime_error("md_exchange_imp_t: login failed");
                        }
                    
                        // login success 
                        subscribe_thread_running_ = true;
                        subscribe_thread_= std::thread(&md_exchange_imp_t::do_subscribe_thread, this);

                        const size_t worker_count = ploutus::utils::resolve_worker_count(threads);
                        for (size_t i = 0; i < worker_count; ++i)
                        {
                            thread_pool_t::spawn(&worker_cpus);
                        }
                    }

                    ~md_exchange_imp_t()
                    {
                        shutdown();
                    }

                    /**
                     * 停推行情：停订阅线程，Release 柜台 API（它的回调线程随之退出），再 join 分发线程池。
                     * 幂等；不得在柜台回调线程或分发线程上调用。之后的订阅请求忽略。
                     */
                    void shutdown()
                    {
                        if (shut_down_.exchange(true))
                        {
                            return;
                        }

                        subscribe_thread_running_ = false;
                        cmd_cv_.notify_all();
                        if (subscribe_thread_.joinable())
                        {
                            subscribe_thread_.join();
                        }

                        if (phost_)
                        {
                            phost_->Release();
                            phost_ = nullptr;
                        }

                        thread_pool_t::kill_all();
                        PLOUTUS_LOGI("[ftdc_md] shutdown server={}", ip_.c_str());
                    }

                    void send(const msg_t& msg, const std::shared_ptr<receptor_i>& receptor)
                    {
                        if (shut_down_)
                        {
                            PLOUTUS_LOGW("[ftdc_md] request ignored after shutdown type={}", msg.type);
                            return;
                        }

                        if (msg.type == msg_t::SUB_MKT)
                        {
                            subscribe(*static_cast<const subscription_t*>(msg.buf), receptor);
                        }
                        else if (msg.type == msg_t::UNS_MKT)
                        {
                            unsubscribe(*static_cast<const unsubscription_t*>(msg.buf), receptor);
                        }
                        else
                        {
                            PLOUTUS_LOGE("[ftdc_md] Unknow type={}", msg.type);
                        }
                    }

                private:
                    virtual void raw_data_process(md_data_field_t& raw)
                    {
                        // debug
                    }

                    void subscribe(const subscription_t& subscription, const std::shared_ptr<receptor_i>& receptor)
                    {
                        const std::string& instrmt = subscription.name();
                        PLOUTUS_LOGD("[ftdc_md][md_exchange_imp] subscribe contract {}", instrmt);

                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        if (subscribed_.find(instrmt) != subscribed_.end())
                        {
                            subscription_result_t sub_result;
                            sub_result.set_name(instrmt);
                            sub_result.set_is_accept(true);
                            msg_t msg = { msg_t::ACK_MKT, &sub_result };
                            receptor->recv(msg);
                            register_receptor(instrmt, receptor);
                            return;
                        }

                        if (subscribing_.find(instrmt) != subscribing_.end())
                        {
                            subscribing_.insert(std::make_pair(instrmt, receptor));
                            return;
                        }

                        to_subscribe_.insert(std::make_pair(instrmt, receptor));

                        if (to_subscribe_.size() >= 30)
                        {
                            cmd_cv_.notify_one();
                        }
                    }

                    void unsubscribe(const unsubscription_t&, const std::shared_ptr<receptor_i>& receptor)
                    {
                        bool complete = true;
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        std::set<std::string> unused_contracts;
                        unregister_receptor(receptor, unused_contracts);
                        for (auto it = subscribing_.begin(); it != subscribing_.end(); ++it)
                        {
                            if (it->second == receptor)
                            {
                                complete = false;
                                PLOUTUS_LOGW("[ftdc_md] The receptor cannot not be fully unsubscribed because it is waiting for some subscription response");
                            }

                            unused_contracts.erase(it->first);
                        }
                        
                        auto it = to_subscribe_.begin();
                        while (it != to_subscribe_.end())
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
                            for (const auto& unused : unused_contracts)
                            {
                                subscribed_.erase(unused);
                                resubscribe_.erase(unused);
                            }
                            size_t i = 0;
                            std::unique_ptr<char *[]> raw_instrs(new char *[unused_contracts.size()]);
                            for (auto& instr : unused_contracts)
                            {
                                PLOUTUS_LOGI("[ftdc_md] Send unsubscription of instrument={}", instr.c_str());
                                raw_instrs[i++] = const_cast<char*>(instr.c_str());
                            }

                            phost_->UnSubscribeMarketData(raw_instrs.get(), unused_contracts.size());
                        }

                        unsubscription_result_t result;
                        result.set_is_complete(complete);
                        msg_t msg = { msg_t::AKU_MKT, &result };
                        receptor->recv(msg);
                    }

                    static cpu_set_t do_get_host_cpu_set(const std::vector<uint32_t> affinity)
                    {
                        cpu_set_t cpus;
                        CPU_ZERO(&cpus);
                        if (affinity.empty())
                        {
                            pthread_getaffinity_np(pthread_self(), sizeof(cpus), &cpus);
                            for(uint32_t cpu = 0; cpu < CPU_SETSIZE && CPU_COUNT(&cpus) > 1; ++cpu)
                            {
                                if (CPU_ISSET(cpu, &cpus))
                                {
                                    CPU_ZERO(&cpus);
                                    CPU_SET(cpu, &cpus);
                                    break;
                                }
                            }
                        }
                        else
                        {
                            for (auto cpu: affinity)
                            {
                                CPU_SET(cpu, &cpus);
                            }
                        }
                        return cpus;
                    }

                    static cpu_set_t do_get_worker_cpu_set(const std::vector<uint32_t> affinity)
                    {
                        cpu_set_t cpus;
                        CPU_ZERO(&cpus);
                        if (affinity.empty())
                        {
                            pthread_getaffinity_np(pthread_self(), sizeof(cpus), &cpus);
                            for(uint32_t cpu = 0; cpu < CPU_SETSIZE && CPU_COUNT(&cpus) > 1; ++cpu)
                            {
                                if (CPU_ISSET(cpu, &cpus))
                                {
                                    CPU_CLR(cpu, &cpus);
                                    break;
                                }
                            }
                        }
                        else
                        {
                            for (auto cpu: affinity)
                            {
                                CPU_SET(cpu, &cpus);
                            }
                        }
                        return cpus;
                    }

                    void do_subscribe_thread()
                    {
                        while (subscribe_thread_running_ == true)
                        {
                            using std::chrono::seconds;
                            std::unique_lock<std::recursive_mutex> lock(mutex_);
                            cmd_cv_.wait_for(lock, seconds(1));
                            send_resubscriptions();
                            while (to_subscribe_.size() > 0)
                            {
                                size_t size = to_subscribe_.size() > 30 ? 30 : to_subscribe_.size();
                                std::unique_ptr<char *[]> raw_instrs(new char *[size]);
                                size_t i = 0;
                                while (size > 0)
                                {
                                    auto begin = to_subscribe_.begin();
                                    auto inserted = subscribing_.insert(*begin);
                                    raw_instrs[i++] = const_cast<char*>((inserted->first).c_str());
                                    to_subscribe_.erase(begin);
                                    size--;
                                }

                                PLOUTUS_LOGI("[ftdc_md] Send subscription of instrument size={}", i);
                                const int rc = phost_->SubscribeMarketData(raw_instrs.get(), i);
                                if (rc != 0)
                                {
                                    // 多半是断线中：这批留在「订阅中」，断线重连、重新登录后补订
                                    PLOUTUS_LOGE("[ftdc_md] subscription not sent rc={} size={}", rc, i);
                                }
                            }
                        }
                    }

                    // 断线后重新登录时调（持 mutex_）：断线前已订上的、发出去还没回音的合约都交给订阅线程重发。
                    // 已订上的补订成功只记日志，不再给 receptor 回 ACK；还在等回音的照常在应答里 ACK。
                    // 旧连接上还没回音的补订作废，重新算
                    void queue_resubscribe()
                    {
                        resubscribing_.clear();
                        resubscribe_.insert(subscribed_.begin(), subscribed_.end());
                        for (const auto& entry : subscribing_)
                        {
                            resubscribe_.insert(entry.first);
                        }
                        PLOUTUS_LOGW("[ftdc_md] logged in again after disconnect, resubscribe contracts={}", resubscribe_.size());
                    }

                    // 订阅线程上调（持 mutex_）：待补订的合约每批 30 个重发
                    void send_resubscriptions()
                    {
                        while (!resubscribe_.empty())
                        {
                            std::vector<std::string> batch;
                            while (!resubscribe_.empty() && batch.size() < 30)
                            {
                                auto first = resubscribe_.begin();
                                resubscribing_.insert(*first);   // 有的包装层在 SubscribeMarketData 里就同步回应答
                                batch.push_back(*first);
                                resubscribe_.erase(first);
                            }

                            std::vector<char*> raw_instrs;
                            for (auto& contract : batch)
                            {
                                raw_instrs.push_back(const_cast<char*>(contract.c_str()));
                            }

                            PLOUTUS_LOGI("[ftdc_md] Send resubscription of instrument size={}", batch.size());
                            const int rc = phost_->SubscribeMarketData(raw_instrs.data(), static_cast<int>(raw_instrs.size()));
                            if (rc != 0)
                            {
                                PLOUTUS_LOGE("[ftdc_md] resubscription not sent rc={} size={}", rc, batch.size());
                            }
                        }
                    }

                private:
                    md_api_t* phost_;                          // CTP Md API 实例
                    std::string ip_;                           // 前置地址（RegisterFront 生命周期）
                    md_loginreq_field_t login_;                // 登录请求字段缓存
                    std::recursive_mutex mutex_;
                    std::atomic<bool> cmd_success_;            // 同步 API 调用是否成功
                    std::atomic<bool> login_finished_;
                    std::condition_variable_any cmd_cv_;       // 等待 OnRsp* 回调唤醒

                    cpu_set_t host_cpus_;                      // subscribe 线程 CPU 亲和
                    std::thread subscribe_thread_;             // 批量 SubscribeMarketData 后台线程
                    obj_pool<market_data_t> md_pool_;          // 行情对象池；OnRtnDepthMarketData 复用
                    std::set<std::string> subscribed_;         // 已成功订阅的合约集合
                    std::set<std::string> resubscribe_;        // 断线重连后待补订的合约（订阅线程去发）
                    std::set<std::string> resubscribing_;      // 已补订、等应答的合约
                    std::atomic<bool> resubscribe_after_login_{ false };  // 断过线：下次登录成功后补订
                    std::atomic<bool> subscribe_thread_running_;
                    std::atomic<bool> shut_down_{ false };      // 见 shutdown()
                    std::multimap<std::string, std::shared_ptr<receptor_i>> to_subscribe_, subscribing_;  // 待订阅/订阅中 → receptor
            };
        }
    }
}
#endif
