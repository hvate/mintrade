/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_imp_t — CTP/FTDC 交易 SPI 模板实现：柜台回报 → protobuf ORD_STS/查询结果。
 *
 * 模板参数绑定各券商 td_*_field 结构；report_handle_t 将 OnRtnOrder/OnRtnTrade 转为 order_result_t，
 * 经 trade_server 责任链回策略。与 md_exchange_imp_t 配对接入实盘/仿真柜台。
 */
#ifndef __PLOUTUS_EXCHANGE_FTDC_TD_EXCHANGE_IMP_T__
#define __PLOUTUS_EXCHANGE_FTDC_TD_EXCHANGE_IMP_T__

#include "os/string_s.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/utils/gbk_to_utf8.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <mutex>
#include <atomic>
#include <string>
#include <chrono>
#include <thread>
#include <optional>
#include <algorithm>
#include <stdexcept>
#include <functional>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <condition_variable>

template <typename>
struct function_first_param;

template <typename C, typename R, typename T, typename... Args>
struct function_first_param<R (C::*)(T, Args...)> {
    using type = T;
};

template <typename C, typename R, typename T, typename... Args>
struct function_first_param<R (C::*)(T, Args...) const> {
    using type = T;
};

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            using ploutus::i::receptor_i;
            using ploutus::protobuf::msg_t;
            using ploutus::time::calendar_time_t;
            using ploutus::protobuf::query_order_t;
            using ploutus::protobuf::place_order_t;
            using ploutus::protobuf::cancel_order_t;
            using ploutus::protobuf::order_result_t;
            using ploutus::protobuf::money_transfer_t;
            using ploutus::protobuf::query_position_t;
            using ploutus::protobuf::query_placeorder_t;
            using ploutus::protobuf::query_depth_result;
            using ploutus::protobuf::batch_place_order_t;
            using ploutus::protobuf::query_instrument_result;
            using ploutus::protobuf::query_commission_result;
            using ploutus::protobuf::query_customercapital_t;

            /*
             * 默认的柜台单号 → local_id：去掉前导空格按十进制解析（CTP OrderRef、REM / XTP 的数字单号）。
             * 单号不是十进制的适配器覆盖 do_get_local_id，与自己生成单号的格式成对。
             */
            inline uint64_t parse_order_ref_id(const std::string& order_ref)
            {
                const auto start = order_ref.find_first_not_of(' ');
                return (start == std::string::npos) ? 0 : std::stoull(order_ref.substr(start), nullptr, 10);
            }

            template <typename td_input_order_field_t>
            struct order_traits
            {
                template <typename login_t>
                static void from_login(td_input_order_field_t& order, const login_t& login)
                {
                    strcpy_s(order.UserID, login.UserID);
                    strcpy_s(order.BrokerID, login.BrokerID);
                    strcpy_s(order.InvestorID, login.UserID);
                }
            };

            template <typename td_input_order_field_t, typename td_rsp_field_t, typename td_trade_field_t, typename td_order_field_t, typename td_input_order_action_t>
            /*
             * PLACE  报单响应；成功静默，失败才推 REJECT
             * ORDER  委托状态变化，主回报流
             * TRADE  逐笔成交
             * ACTION 撤单请求响应
             * 
             * 模板参数里的 td_*_field 必须是 trivially copyable 的 C 结构体（CTP 结构体满足）；
             * union 内按成员赋值，非 POD 类型会 UB。
             */
            struct report_handle_t
            {
                report_handle_t() = default;

                report_handle_t(const td_trade_field_t& trade, uint64_t now)
                  : time(now)
                {
                    type = TRADE;
                    data.traded = trade;
                }

                report_handle_t(const td_order_field_t& order, uint64_t now)
                  : time(now)
                {
                    type = ORDER;
                    data.order = order;
                }

                report_handle_t(const td_input_order_field_t& order, const td_rsp_field_t& resp, uint64_t now)
                  : time(now)
                {
                    type = PLACE;
                    data.placed = { order, resp };
                }

                report_handle_t(const td_input_order_action_t& action, const td_rsp_field_t& resp, uint64_t now)
                  : time(now)
                {
                    type = ACTION;
                    data.action = { action, resp };
                }

                enum { PLACE, TRADE, ORDER, ACTION } type;
                union 
                {
                    struct
                    {
                        td_input_order_field_t order;
                        td_rsp_field_t resp;
                    } placed;
                        
                    td_order_field_t order;
                    td_trade_field_t traded;

                    struct
                    {
                        td_input_order_action_t action;
                        td_rsp_field_t resp;
                    } action;
                } data;
                uint64_t time = 0;
            };

            struct query_result_impt_t
            {
                std::shared_ptr<query_depth_result> depth;
                std::shared_ptr<query_instrument_result> instru;
                std::shared_ptr<query_commission_result> commission;
                std::shared_ptr<query_position_t> position; 
                std::shared_ptr<query_placeorder_t> placeorder; 
                std::shared_ptr<query_customercapital_t> customercapital; 
                enum { DEPTH, INSTRU, COMMISS, POSITION, PLACEORDER, CUSTOMERCAPITAL } type;
                std::string id;                  
            };

            /* 按查询种类建空结果；不支持的种类返回空。带 succeed 的结果先为 false，成功收尾时置 true。 */
            inline std::shared_ptr<query_result_impt_t> make_query_result(const query_order_t& query, int request_id)
            {
                auto data = std::make_shared<query_result_impt_t>();
                data->id = std::to_string(request_id);
                switch (query.kind())
                {
                    case query_order_t::DEPTH:
                        data->type = query_result_impt_t::DEPTH;
                        data->depth = std::make_shared<query_depth_result>();
                        data->depth->set_id(data->id);
                        break;

                    case query_order_t::INSTR:
                        data->type = query_result_impt_t::INSTRU;
                        data->instru = std::make_shared<query_instrument_result>();
                        break;

                    case query_order_t::COMMISS:
                        data->type = query_result_impt_t::COMMISS;
                        data->commission = std::make_shared<query_commission_result>();
                        data->commission->set_contract(query.contract());
                        data->commission->set_succeed(false);
                        break;

                    case query_order_t::POSITION:
                        data->type = query_result_impt_t::POSITION;
                        data->position = std::make_shared<query_position_t>();
                        data->position->set_succeed(false);
                        break;

                    case query_order_t::PLACEORDER:
                        data->type = query_result_impt_t::PLACEORDER;
                        data->placeorder = std::make_shared<query_placeorder_t>();
                        data->placeorder->set_succeed(false);
                        break;

                    case query_order_t::CUSTOMERCAPITAL:
                        data->type = query_result_impt_t::CUSTOMERCAPITAL;
                        data->customercapital = std::make_shared<query_customercapital_t>();
                        data->customercapital->set_succeed(false);
                        break;

                    default:
                        return nullptr;
                }
                return data;
            }

            /* 取查询结果里某一种的缓冲；种类不符时为空。 */
            template <typename result_t>
            std::shared_ptr<result_t> query_payload(const query_result_impt_t& data)
            {
                if constexpr (std::is_same_v<result_t, query_depth_result>)
                {
                    return data.depth;
                }
                else if constexpr (std::is_same_v<result_t, query_position_t>)
                {
                    return data.position;
                }
                else if constexpr (std::is_same_v<result_t, query_placeorder_t>)
                {
                    return data.placeorder;
                }
                else if constexpr (std::is_same_v<result_t, query_instrument_result>)
                {
                    return data.instru;
                }
                else if constexpr (std::is_same_v<result_t, query_commission_result>)
                {
                    return data.commission;
                }
                else
                {
                    static_assert(std::is_same_v<result_t, query_customercapital_t>, "unknown query result type");
                    return data.customercapital;
                }
            }

            template <
            typename td_api_t,
            typename td_spi_i,
            typename td_loginreq_field_t,
            typename td_loginrsp_field_t,
            typename td_input_order_field_t,
            typename td_input_order_action_t,
            typename td_order_field_t,
            typename td_trade_field_t,
            typename td_rsp_field_t>

            class td_exchange_imp_t : public td_spi_i
            {
                private:
                    typedef std::function<td_api_t*()> create_phost_func_t;

                    /* 进行中的查询：发出请求前由模板按种类建好结果缓冲，适配器的回调往里追加 */
                    struct pending_query_t
                    {
                        std::shared_ptr<receptor_i> receptor;
                        query_order_t query;
                        std::shared_ptr<query_result_impt_t> result;
                    };
                    typedef report_handle_t<td_input_order_field_t, td_rsp_field_t, td_trade_field_t, td_order_field_t, td_input_order_action_t> report_t;

                    /* 一笔在途委托。表由 mutex_ 护；快照内容由回调线程持 report_mutex_ 更新 */
                    struct tracked_order_t
                    {
                        uint64_t local_id = 0;
                        std::shared_ptr<order_result_t> result;          // 回报快照
                        std::weak_ptr<receptor_i> receptor;              // 逐单接收者
                        std::unordered_set<std::string> seen_trades;     // 已处理的成交去重键
                    };

                    /* 撤单要用的在途委托标识（复制出来，不复制整条快照） */
                    struct tracked_ref_t
                    {
                        std::string order_id;                            // 柜台单号（CTP OrderRef 等）
                        uint64_t local_id = 0;
                        std::string exch_id;                             // 交易所单号；柜台还没回时为空
                    };

                    static td_api_t* _create_phost()
                    {
                        return td_api_t::CreateFtdcTraderApi();
                    }

                    void handle(const report_t& rep, const std::shared_ptr<receptor_i>& expected = {})
                    {
                        handle_report(get_report_order_id(rep), rep, expected);
                    }

                    /*
                     * 按给定的柜台单号处理一条回报。同步发送失败时调用方已知道单号，
                     * 不依赖适配器能否从柜台结构里取出单号（REM / XTP 的撤单结构里没有）。
                     */
                    void handle_report(const std::string& adapter_order_id, const report_t& rep,
                                       const std::shared_ptr<receptor_i>& expected = {})
                    {
                        std::shared_ptr<receptor_i> receptor;
                        std::shared_ptr<order_result_t> result;

                        std::unique_lock<std::mutex> report_lock(report_mutex_);
                        find_tracked_order(adapter_order_id, receptor, result);
                        if (expected && (!result || receptor != expected)) return;

                        // 恢复查询（expected 非空）已按原会话匹配；实时回报需核对归属，
                        // 不属于该订单的委托回报按外部委托处理，成交回报直接忽略。
                        if (result && !expected && !report_matches_order(rep, *result))
                        {
                            PLOUTUS_LOGW("[ftdc_td][report] ignore report not belonging to tracked order local_id={} type={}",
                                adapter_order_id, static_cast<int>(rep.type));
                            result.reset();
                        }

                        if (!result)
                        {
                            report_lock.unlock();
                            handle_untracked_report(adapter_order_id, rep);
                            return;
                        }

                        order_result_t snapshot;
                        if (!apply_tracked_report(adapter_order_id, rep, receptor, *result, snapshot)) return;
                        report_lock.unlock();
                        msg_t rsp = { msg_t::ORD_STS, &snapshot };
                        receptor->recv(rsp);
                    }

                    /*
                     * 在途委托的回报（持 report_mutex_ 调用）：更新在途快照，终态时移出跟踪。
                     * 要推给接收方时返回 true，并给出推送用的快照
                     */
                    bool apply_tracked_report(const std::string& adapter_order_id, const report_t& rep,
                                              const std::shared_ptr<receptor_i>& receptor, order_result_t& result,
                                              order_result_t& snapshot)
                    {
                        PLOUTUS_LOGD("[ftdc_td] handle internal report local_id={}", adapter_order_id);
                        if (!receptor)
                        {
                            PLOUTUS_LOGW("[ftdc_td] receptor expired local_id={}", adapter_order_id);
                            if (result.done()) erase_tracked_order(adapter_order_id);
                            return false;
                        }

                        if (rep.type == report_t::TRADE && !first_seen_trade(adapter_order_id, rep.data.traded)) return false;

                        if (!update_result(rep, result)) return false;

                        result.set_timestamp(rep.time);
                        if (result.done())
                        {
                            PLOUTUS_LOGD("[ftdc_td] order done local_id={} status={}", adapter_order_id, done_status_name(result));
                            erase_tracked_order(adapter_order_id);
                        }
                        snapshot = result;
                        return true;
                    }

                    /*
                     * 不在途的回报：外部撤单（EXT_ABT）被拒回给发起方；外部委托（其他终端 / 会话 / 上次运行）
                     * 推给 Ts 做自成交检查，有 EXT_ABT 发起方的也推给它
                     */
                    void handle_untracked_report(const std::string& adapter_order_id, const report_t& rep)
                    {
                        if (rep.type == report_t::ACTION)
                        {
                            notify_external_cancel_rejected(rep);
                            return;
                        }

                        if (rep.type != report_t::ORDER) return;
                        // 外部成交回报不推给 Ts；自成交检查目前只依赖 ORDER 里的累计成交量。
                        // 如果 Ts 需要逐笔外部成交，在这里补 TRADE 分支并推给 listener。

                        const std::string exch_id = do_get_exch_order_id(rep.data.order);
                        const auto receptor = find_external_receptor(exch_id);
                        const auto listener = external_order_listener();
                        if (!receptor && !listener)
                        {
                            PLOUTUS_LOGW("[ftdc_td][report] unknown order local_id={} exch_id={}", adapter_order_id, exch_id);
                            return;
                        }

                        PLOUTUS_LOGD("[ftdc_td][report] external order local_id={} exch_id={}", adapter_order_id, exch_id);
                        order_result_t result;
                        get_result_from_td(rep.data.order, result);
                        result.set_timestamp(rep.time);
                        msg_t rsp = { msg_t::ORD_STS, &result };
                        if (listener) listener->recv(rsp);

                        if (!receptor) return;
                        receptor->recv(rsp);

                        if (!result.done())
                        {
                            PLOUTUS_LOGD("[ftdc_td][report] external order working local_id={} exch_id={}", adapter_order_id, exch_id);
                            return;
                        }
                        PLOUTUS_LOGI("[ftdc_td][report] external order done local_id={} exch_id={} status={}", adapter_order_id, exch_id,
                            done_status_name(result));
                        erase_external_receptor(exch_id);
                    }

                    /* 成交去重：同一委托的同一笔成交只处理一次（续传、查询都可能重复推）。适配器不给去重键时不去重 */
                    bool first_seen_trade(const std::string& adapter_order_id, const td_trade_field_t& trade)
                    {
                        const std::string trade_key = do_get_td_trade_key(trade);
                        if (trade_key.empty()) return true;
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto it = tracked_orders_.find(adapter_order_id);
                        return it == tracked_orders_.end() || it->second.seen_trades.insert(trade_key).second;
                    }

                    static const char* done_status_name(const order_result_t& result)
                    {
                        switch (result.status())
                        {
                            case order_result_t::REJECT:
                                return "rejected";

                            case order_result_t::CANCEL:
                                return "canceled";

                            default:
                                return "filled";
                        }
                    }

                    static uint64_t now_ns()
                    {
                        return calendar_time_t::local_time().nano_since_epoch();
                    }

                public:
                    /*
                     * 登记外部委托监听者：本进程未跟踪的委托回报（ORD_STS）会推给它。
                     * 只保存弱引用；监听者析构后自动失效。
                     */
                    void set_external_order_receptor(const std::shared_ptr<receptor_i>& receptor)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        external_order_receptor_ = receptor;
                    }

                    /* 登记连接状态监听者（TD_SESSION）：只保存弱引用；已有状态时立即推一次当前状态。 */
                    void set_session_receptor(const std::shared_ptr<receptor_i>& receptor)
                    {
                        ploutus::protobuf::td_session_t current;
                        {
                            std::unique_lock<std::mutex> lock(session_mutex_);
                            session_receptor_ = receptor;
                            if (!session_.has_state() || !receptor) return;
                            current = session_;
                        }
                        msg_t msg = { msg_t::TD_SESSION, &current };
                        receptor->recv(msg);
                    }

                    virtual void OnRspOrderAction(td_input_order_action_t* pInputAction, td_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                    {
                        if (!pInputAction)
                        {
                            PLOUTUS_LOGE("[ftdc_td] OnRspOrderAction null field request_id={}", nRequestID);
                            return;
                        }

                        td_rsp_field_t error{};
                        const td_rsp_field_t* resp = pRspInfo;
                        if (!resp)
                        {
                            error.ErrorID = -1;
                            resp = &error;
                            PLOUTUS_LOGW("[ftdc_td] OnRspOrderAction null rsp_info request_id={}, treating as error", nRequestID);
                        }

                        if (do_handle_action()) handle(report_t(*pInputAction, *resp, now_ns()));

                        if (pRspInfo->ErrorID == 0) 
                        {
                            PLOUTUS_LOGD("[ftdc_td][cancel_order] cancel accepted request_id={}", nRequestID);
                        }
                        else 
                        {
                            PLOUTUS_LOGW("[ftdc_td][cancel_order] cancel rejected error_id={} error_msg={}", pRspInfo->ErrorID, ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg));
                        }
                    }

                    virtual void OnRspOrderInsert(td_input_order_field_t* pInputOrder, td_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                    {
                        if (!pInputOrder || !pRspInfo)
                        {
                            PLOUTUS_LOGE("[ftdc_td] OnRspOrderInsert null field request_id={}", nRequestID);
                            return;
                        }

                        td_rsp_field_t error{};
                        const td_rsp_field_t* resp = pRspInfo;
                        if (!resp)
                        {
                            error.ErrorID = -1;
                            resp = &error;
                            PLOUTUS_LOGW("[ftdc_td] OnRspOrderInsert null rsp_info request_id={}, treating as error", nRequestID);
                        }

                        handle(report_t(*pInputOrder, *pRspInfo, now_ns()));
                    }

                    virtual void OnRtnTrade(td_trade_field_t* pTrade) override final
                    {
                        if (!pTrade)
                        {
                            PLOUTUS_LOGW("[ftdc_td] OnRtnTrade null field");
                            return;
                        }

                        handle(report_t(*pTrade, now_ns()));
                    }

                    virtual void OnRtnOrder(td_order_field_t* pOrder) override final
                    {
                        if (!pOrder)
                        {
                            PLOUTUS_LOGW("[ftdc_td] OnRtnOrder null field");
                            return;
                        }

                        handle(report_t(*pOrder, now_ns()));
                    }

                    virtual void OnFrontConnected() override
                    {
                        PLOUTUS_LOGI("[ftdc_td] front connected broker={} user={}", login_.BrokerID, login_.UserID);
                        publish_session(ploutus::protobuf::td_session_t::CONNECTED, 0, "front connected");
                        if (!needs_authenticate())
                        {
                            request_login();
                            return;
                        }

                        const int rc = do_authenticate();
                        if (rc != 0)
                        {
                            PLOUTUS_LOGE("[ftdc_td] authenticate request not sent rc={}", rc);
                            fail_login(rc, "authenticate request not sent");
                        }
                    }

                    /*
                     * 断线：推 DISCONNECTED。自带重连的柜台 API（CTP、USTP）重连后会再走 OnFrontConnected → 登录；
                     * 不会自己重连的（needs_reconnect() 为真，目前是 XTP；REM 还没接入）由模板的重连线程接着重连。
                     * 柜台回调名不同的适配器在自己的 SPI 包装里转到这里。
                     * 还在等应答的查询随旧会话作废（重连后柜台不会补发），按失败交付给发起方。
                     */
                    virtual void OnFrontDisconnected(int nReason) override final
                    {
                        PLOUTUS_LOGW("[ftdc_td] front disconnected broker={} user={} reason={}", login_.BrokerID, login_.UserID, nReason);
                        publish_session(ploutus::protobuf::td_session_t::DISCONNECTED, nReason, "front disconnected");
                        fail_pending_queries(nReason);
                        request_reconnect();
                    }

                    virtual void OnRspUserLogin(td_loginrsp_field_t* pRspUserLogin, td_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override
                    {
                        std::string trading_day;
                        const bool is_ok = !(pRspInfo) && (pRspInfo->ErrorID != 0);
                        if (is_ok && pRspUserLogin)
                        {
                            {
                                std::unique_lock<std::mutex> lock(mutex_);
                                login_rsp_ = *pRspUserLogin;
                            }
                            trading_day = do_login_trading_day(*pRspUserLogin);
                            PLOUTUS_LOGI("[ftdc_td] login succeeded trading_day={}", trading_day);
                        }
                        else
                        {
                            PLOUTUS_LOGE("[ftdc_td] login failed error_id={} error_msg={}",
                                pRspInfo ? pRspInfo->ErrorID : -1, pRspInfo ? ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg) : std::string("null pRspInfo"));
                        }
                        complete_login_attempt(is_ok);

                        // 解锁后再推：监听者可能在回调里调回本对象
                        if (is_ok)
                        {
                            publish_session(ploutus::protobuf::td_session_t::LOGGED_IN, 0, "login succeeded", trading_day);
                        }
                        else
                        {
                            publish_session(ploutus::protobuf::td_session_t::LOGIN_FAILED, pRspInfo ? pRspInfo->ErrorID : -1,
                                "login failed");
                        }
                    }
                
                    void run()
                    {
                        typedef typename function_first_param<decltype(&td_api_t::SubscribePrivateTopic)>::type tert_t;
                        phost_->RegisterSpi(this);
                        PLOUTUS_LOGI("[ftdc_td] connecting front={}", ip_.c_str());
                        phost_->RegisterFront(const_cast<char*>(&ip_[0]));
                        phost_->SubscribePublicTopic(static_cast<tert_t>(resume_));
                        phost_->SubscribePrivateTopic(static_cast<tert_t>(private_topic_resume()));
                        phost_->Init();

                        std::unique_lock<std::mutex> lock(mutex_);
                        if (!login_cv_.wait_for(lock, std::chrono::seconds(30), [this] { return login_done_.load(); }))
                        {
                            //TODO 注意死锁
                            abort_run("td_exchange_imp_t: login timeout");
                        }

                        if (!login_ok_.load())
                        {
                            PLOUTUS_LOGE("[ftdc_td] TD login failed");
                            //TODO 注意死锁
                            abort_run("td_exchange_imp_t: login failed");
                        }

                        // 首次登录成功后才接管重连；首次连不上 / 登录失败仍由上面直接报错
                        lock.unlock();
                        if (needs_reconnect())
                        {
                            reconnect_thread_ = std::thread([this] { reconnect_loop(); });
                        }
                    }

                    td_exchange_imp_t(const std::string& ip, 
                        const std::string& broker, 
                        const std::string& user, 
                        const std::string& password, 
                        int resume, td_api_t* phost, 
                        bool run_now = true)
                          : phost_(phost), resume_(resume), ip_(ip)
                    {
                        strcpy_s(login_.UserID, user.c_str());
                        strcpy_s(login_.BrokerID, broker.c_str());
                        strcpy_s(login_.Password, password.c_str());
                        if (run_now) run();
                    }

                    td_exchange_imp_t(
                        const std::string& ip,
                        const std::string& broker,
                        const std::string& user,
                        const std::string& password,
                        int resume,
                        create_phost_func_t create_phost_func = &_create_phost,
                        bool run_now = true)
                          : td_exchange_imp_t(ip, broker, user, password, resume, create_phost_func(), run_now)
                    {
                    }

                    ~td_exchange_imp_t()
                    {
                        shutdown();
                    }

                    /*
                     * 断开柜台：先停重连线程（正在进行的那次重连做完才返回），再 Release 柜台 API
                     * （它的回调线程随之退出），之后不再有回报。
                     * 幂等；不得在柜台回调线程或重连线程上调用。之后的请求记 ERROR 丢弃，所以要在 Ts 关停之后调。
                     * 适配器的析构要先调它：重连线程会调适配器的 do_reconnect。
                     */
                    void shutdown()
                    {
                        if (shut_down_.exchange(true)) return;

                        stop_reconnect();
                        if (phost_)
                        {
                            phost_->Release();
                            phost_ = nullptr;
                        }
                        PLOUTUS_LOGI("[ftdc_td] shutdown front={}", ip_.c_str());
                    }

                    void send(msg_t& req, std::shared_ptr<receptor_i> receptor)
                    {
                        if (shut_down_)
                        {
                            PLOUTUS_LOGE("[ftdc_td] request dropped after shutdown type={}", req.type);
                            return;
                        }

                        switch (req.type)
                        {
                            case msg_t::ABT_ORD:
                                send_cancel(*static_cast<cancel_order_t*>(req.buf));
                                break;

                            case msg_t::QUE_ORD:
                                send_query(*static_cast<query_order_t*>(req.buf), receptor);
                                break;

                            case msg_t::EXT_ABT:
                                send_external_cancel(*static_cast<cancel_order_t*>(req.buf), receptor);
                                break;

                            case msg_t::MONEY_TRANS_ORD:
                                do_money_trans_action(*static_cast<money_transfer_t*>(req.buf), phost_);
                                break;

                            case msg_t::PLC_ORD:
                                send_place_order(*static_cast<const place_order_t*>(req.buf), receptor);
                                break;

                            case msg_t::BAT_PLC_ORD:
                                send_batch_order(*static_cast<const batch_place_order_t*>(req.buf), receptor);
                                break;

                            default:
                                PLOUTUS_LOGE("[ftdc_td] send unknown msg type={}", static_cast<int>(req.type));
                                break;
                        }
                    }

                private:
                    /* PLC_ORD：先登记并推 NEW，再调柜台。plc_mutex_ 保证先登记的单先发出 */
                    void send_place_order(const place_order_t& place_order, const std::shared_ptr<receptor_i>& receptor)
                    {
                        td_input_order_field_t order;
                        memset(&order, 0, sizeof(order));
                        order_traits<td_input_order_field_t>::from_login(order, login_);

                        auto result = make_new_result(place_order);
                        msg_t rsp = { msg_t::ORD_STS, result.get() };
                        std::string id;
                        int submit_error = 0;
                        {
                            // plc_mutex_ 覆盖 do_proto2td_order → track_order → recv → do_submit_order：
                            // 保证 OrderRef 递增且先登记的单先发出。receptor_i::recv 必须是异步投递，
                            // 否则策略在 NEW 回调里重入 send() 会死锁。
                            std::unique_lock<std::mutex> lock(plc_mutex_);
                            try
                            {
                                id = do_proto2td_order(place_order, order);
                                stamp_order_session(*result);
                                track_order(id, receptor, result);
                                receptor->recv(rsp);
                            }
                            catch (...)
                            {
                                // 尚未调用柜台。逐单接收者能在没有 OrderRef 时确认本地拒单。
                                if (result->has_local_id()) erase_tracked_order(id);
                                lock.unlock();
                                result->set_status(order_result_t::REJECT);
                                result->set_done(true);
                                result->set_cancel(place_order.volume());
                                result->set_cancel_volume(place_order.volume());
                                result->set_remain_volume(0);
                                receptor->recv(rsp);
                                return;
                            }
                            submit_error = do_submit_order(order, next_request_id());
                        }

                        if (submit_error != 0)
                        {
                            PLOUTUS_LOGW("[ftdc_td][place_order] request failed order_ref={} error={}", id, submit_error);
                            report_send_failure(id, order, submit_error);
                            return;
                        }

                        PLOUTUS_LOGD("[ftdc_td][place_order] submit order_ref={} price={} volume={}", id, place_order.price(), place_order.volume());
                    }

                    /* BAT_PLC_ORD：没有柜台实现批量报单，逐笔按 PLC_ORD 发，每笔各自登记、各自回报 */
                    void send_batch_order(const batch_place_order_t& batch, const std::shared_ptr<receptor_i>& receptor)
                    {
                        for (const auto& item : batch.order_list())
                        {
                            send_place_order(item, receptor);
                        }
                    }

                    /* ABT_ORD：按 local_id 找到在途委托，带上它的柜台单号撤单 */
                    void send_cancel(cancel_order_t& cancel_order)
                    {
                        const auto tracked = find_tracked(cancel_order.local_id());
                        if (!tracked)
                        {
                            PLOUTUS_LOGE("[ftdc_td][cancel_order] unknown local_id={}", cancel_order.local_id());
                            return;
                        }
                        cancel_order.set_exchange_id(tracked->exch_id);

                        int submit_error = 0;
                        td_input_order_action_t action;

                        try
                        {
                            submit_error = submit_cancel(cancel_order, action);
                        }
                        catch (const std::exception& e)
                        {
                            submit_error = -1;
                            PLOUTUS_LOGE("[ftdc_td][cancel_order] build action failed local_id={} err={}", cancel_order.local_id(), e.what());
                        }

                        if (submit_error != 0)
                        {
                            PLOUTUS_LOGW("[ftdc_td][cancel_order] request failed local_id={} error={}", cancel_order.local_id(), submit_error);
                            report_send_failure(tracked->order_id, action, submit_error);
                            return;
                        }

                        PLOUTUS_LOGD("[ftdc_td][cancel_order] cancel placed local_id={}", cancel_order.local_id());
                    }

                    /*
                     * EXT_ABT：按交易所单号撤单。在途委托的回报照常回给原接收者；
                     * 不在途的（其他会话 / 上次运行的委托）记下发起方，回报回给它
                     */
                    void send_external_cancel(cancel_order_t& cancel_order, const std::shared_ptr<receptor_i>& receptor)
                    {
                        if (cancel_order.exchange_id().empty())
                        {
                            PLOUTUS_LOGW("[ftdc_td][external_cancel] cannot cancel empty exch_id");
                            return;
                        }

                        const std::string exch_id = do_format_exch_id(cancel_order.exchange_id());
                        cancel_order.set_exchange_id(exch_id);

                        const auto tracked = find_tracked_by_exch_id(exch_id);
                        if (tracked)
                        {
                            PLOUTUS_LOGD("[ftdc_td][external_cancel] reconnect exch_id={} local_id={}", exch_id, tracked->local_id);
                            cancel_order.set_local_id(tracked->local_id);
                        }
                        else
                        {
                            PLOUTUS_LOGD("[ftdc_td][external_cancel] add receptor exch_id={}", exch_id);
                            add_external_receptor(exch_id, receptor);
                        }

                        int submit_error = 0; 
                        td_input_order_action_t action;
                        
                        try
                        {
                            submit_error = submit_cancel(cancel_order, action);
                        }
                        catch (const std::exception& e)
                        {
                            submit_error = -1;
                            PLOUTUS_LOGE("[ftdc_td][external_cancel] build action failed exch_id={} err={}", exch_id, e.what());
                        }

                        if (submit_error != 0)
                        {
                            PLOUTUS_LOGW("[ftdc_td][external_cancel] request failed exch_id={} error={}", exch_id, submit_error);
                            if (tracked)
                            {
                                report_send_failure(tracked->order_id, action, submit_error);
                            }
                            else
                            {
                                notify_external_cancel_rejected(exch_id, submit_error, now_ns());
                            }
                            return;
                        }

                        PLOUTUS_LOGD("[ftdc_td][external_cancel] cancel placed exch_id={}", exch_id);
                    }

                    /* QUE_ORD：按种类建好结果缓冲、按请求号登记，再发请求；没发出去按失败交付 */
                    void send_query(query_order_t& query_order, const std::shared_ptr<receptor_i>& receptor)
                    {
                        const int req_id = next_request_id();
                        auto result = make_query_result(query_order, req_id);
                        if (!result)
                        {
                            PLOUTUS_LOGW("[ftdc_td][query] unsupported kind={} id={}", static_cast<int>(query_order.kind()), req_id);
                            return;
                        }

                        {
                            // 回调线程按请求号找缓冲：登记须持锁，且须在发出请求前完成
                            std::unique_lock<std::mutex> lock(mutex_);
                            pending_queries_[req_id] = pending_query_t{ receptor, query_order, std::move(result) };
                        }

                        int send_rc = 0; 
                        try
                        {
                            send_rc = do_query_action_with_id(query_order, phost_, req_id);
                        }
                        catch (const std::exception& e)
                        {
                            send_rc = -1;
                            PLOUTUS_LOGE("[ftdc_td][query] send failed kind={} id={} err={}", static_cast<int>(query_order.kind()), req_id, e.what());
                        }

                        if (send_rc != 0) fail_query_rsp(req_id, send_rc);
                    }

                    /* 新委托的第一条回报：NEW，未成交、未撤，剩余为委托量 */
                    static std::shared_ptr<order_result_t> make_new_result(const place_order_t& place_order)
                    {
                        auto result = std::make_shared<order_result_t>();
                        result->set_contract(place_order.contract());
                        result->set_status(order_result_t::NEW);
                        result->set_done(false);
                        result->set_target_px(place_order.price());
                        result->set_target_vo(place_order.volume());
                        result->set_price(place_order.price());
                        result->set_direction(place_order.direction());
                        result->set_time_condition(place_order.time_condition());
                        result->set_filled_volume(0);
                        result->set_cancel_volume(0);
                        result->set_remain_volume(place_order.volume());
                        result->set_exchange_id("");
                        if (place_order.has_logical_id()) result->set_logical_id(place_order.logical_id());
                        return result;
                    }

                    /* 组装撤单结构并发给柜台（abt_mutex_ 串行），返回 API 的同步返回码；action 留给发送失败时回报用 */
                    int submit_cancel(const cancel_order_t& cancel_order, td_input_order_action_t& action)
                    {
                        memset(&action, 0, sizeof(action));
                        order_traits<td_input_order_action_t>::from_login(action, login_);
                        const auto login = login_response();
                        std::unique_lock<std::mutex> lock(abt_mutex_);
                        do_proto2td_action(login, cancel_order, action);
                        return do_submit_cancel(action, next_request_id());
                    }

                    /* 请求没发出去：按柜台带错误码的应答处理，报单转 REJECT、撤单转 CANCEL_REJECTED */
                    template <typename field_t>
                    void report_send_failure(const std::string& id, const field_t& field, int error_code)
                    {
                        td_rsp_field_t error{};
                        error.ErrorID = error_code;
                        handle_report(id, report_t(field, error, now_ns()));
                    }

                protected:
                    /* 查询记录也通过原回报路径去重，且必须仍属于发起查询的逐单接收者。 */
                    template <typename field_t>
                    void replay_order_report(const field_t& field, const std::shared_ptr<receptor_i>& receptor)
                    {
                        handle(report_t(field, now_ns()), receptor);
                    }

                    virtual void stamp_order_session(order_result_t&) {}

                    template <typename td_offsetflag_t>
                    static td_offsetflag_t do_proto2td_offsetflag(const place_order_t& order, const td_offsetflag_t& OPEN, const td_offsetflag_t& CLOSE, const td_offsetflag_t& CLOSETODAY, const td_offsetflag_t& CLOSEYESTERDAY)
                    {
                        switch (order.direction())
                        {
                            case place_order_t::OPEN:
                                return OPEN;

                            case place_order_t::CLOSE:
                                return CLOSE;

                            case place_order_t::CLOSE_TODAY:
                                return CLOSETODAY;

                            case place_order_t::CLOSE_YESTERDAY:
                                return CLOSEYESTERDAY;

                            default:
                                return 0;
                        }
                    }

                    template <typename td_timecond_t>
                    static td_timecond_t do_proto2td_timecond(const place_order_t& order, const td_timecond_t& IOC, const td_timecond_t& GFD)
                    {
                        switch (order.time_condition())
                        {
                            case place_order_t::IOC:
                                return IOC;

                            case place_order_t::GFD:
                                return GFD;

                            default:
                                return 0;
                        }
                    }

                    template <typename td_direction_t>
                    static td_direction_t do_proto2td_direction(const place_order_t& order, const td_direction_t& BUY, const td_direction_t& SELL)
                    {
                        return (order.volume() > 0) ? BUY : SELL;
                    }

                private:
                    virtual void set_loginreq_field(td_loginreq_field_t& login)
                    {
                    }

                    /* 银证转账：目前没有柜台实现，收到就报错，不静默丢弃 */
                    virtual void do_money_trans_action(money_transfer_t& money_trans_order, td_api_t* to)
                    {
                        PLOUTUS_LOGE("[ftdc_td] money transfer not supported by this counter account={}", money_trans_order.account());
                    }

                    /*
                     * 返回柜台 API 的同步返回码：0 表示请求已发出；非 0 表示没发出去，
                     * send() 把它转成拒单（REJECT）或撤单被拒（CANCEL_REJECTED）回报。
                     * 返回值约定不同的柜台（如成功时返回订单号）在自己的 API 包装里换算成这个约定。
                     */
                    virtual int do_submit_order(td_input_order_field_t& order, int request_id)
                    {
                        return phost_->ReqOrderInsert(&order, request_id);
                    }

                    virtual int do_submit_cancel(td_input_order_action_t& action, int request_id)
                    {
                        return phost_->ReqOrderAction(&action, request_id);
                    }

                    /*
                     * 发出查询请求。请求前模板已按种类建好结果缓冲：回调里用 pending_result<结果类型>(id) 取出追加，
                     * 最后一包用 complete_query / finish_query / fail_query_rsp 收尾交付
                     */
                    virtual int do_query_action_with_id(query_order_t&, td_api_t*, int)
                    {
                        return -1;
                    }

                    /* 柜台单号 → local_id，须与适配器在 do_proto2td_order 里生成单号的格式成对。默认按十进制解析 */
                    virtual uint64_t do_get_local_id(const std::string& td_order_id)
                    {
                        return parse_order_ref_id(td_order_id);
                    }

                    /*
                     * 委托离开在途跟踪（终态，或接收方已失效）后调用，不持模板的锁；
                     * 适配器借此清掉按委托记下的撤单标识等
                     */
                    virtual void do_forget_order(uint64_t /*local_id*/)
                    {
                    }

                    /* 旧适配器接口名：此处取成交所属订单的柜台编号。 */
                    virtual std::string do_get_td_trade_id(const td_trade_field_t& trade) = 0;

                    /* 成交自身的去重键；适配器未提供时不做此项去重。 */
                    virtual std::string do_get_td_trade_key(const td_trade_field_t&)
                    {
                        return {};
                    }

                    /*
                     * 回报归属核对：按柜台编号找到的在途订单，还需确认回报确实属于它
                     * （柜台编号可能只在会话内唯一）。默认不核对。
                     */
                    virtual bool do_order_report_matches(const td_order_field_t&, const order_result_t&)
                    {
                        return true;
                    }

                    virtual bool do_trade_report_matches(const td_trade_field_t&, const order_result_t&)
                    {
                        return true;
                    }

                    /*
                     * 私有流（委托 / 成交回报）的续传方式，默认与公有流一致。
                     * 柜台可覆盖为断点续传，使断线期间的回报在重连后补发。
                     */
                    virtual int private_topic_resume() const
                    {
                        return resume_;
                    }

                    virtual std::string do_get_td_order_id(const td_order_field_t& order) = 0;
                    virtual std::string do_get_exch_order_id(const td_order_field_t& order) = 0;
                    virtual std::string do_get_td_place_id(const td_input_order_field_t& order) = 0;
                    virtual std::string do_proto2td_order(const place_order_t& from, td_input_order_field_t& to) = 0;
                    virtual void do_proto2td_action(const td_loginrsp_field_t& rsp, const cancel_order_t& from, td_input_order_action_t& to) = 0;

                    virtual std::string do_get_td_order_id(const td_input_order_action_t& action)
                    {
                        return std::string("");
                    }

                    virtual bool do_td2proto_result(const td_trade_field_t& trade, order_result_t& result) = 0;
                    virtual bool do_td2proto_result(const td_order_field_t& order, order_result_t& result) = 0;
                    virtual bool do_td2proto_result(const td_input_order_field_t& order, const td_rsp_field_t& resp, order_result_t& result) = 0;

                    virtual bool do_td2proto_result(const td_input_order_action_t& action, const td_rsp_field_t& resp, order_result_t& result)
                    {
                        if (resp.ErrorID != 0)
                        {
                            result.set_status(order_result_t::CANCEL_REJECTED);
                            result.set_done(false);
                            return true;
                        }
                        return false;
                    }

                    virtual void get_result_from_td(const td_order_field_t& order, order_result_t& result)
                    {
                        return;
                    }

                    virtual bool do_handle_action()
                    {
                        return true;
                    }

                    /* 撤单应答里的交易所委托编号；不提供的柜台无法回报外部撤单（EXT_ABT）被拒 */
                    virtual std::string do_get_action_exch_id(const td_input_order_action_t&)
                    {
                        return std::string();
                    }

                    virtual std::string do_format_exch_id(const std::string& exch_id)
                    {
                        return exch_id;
                    }

                private:
                    /* 外部撤单（EXT_ABT）被柜台拒绝：按交易所编号找到发起方，回 CANCEL_REJECTED */
                    void notify_external_cancel_rejected(const report_t& rep)
                    {
                        if (rep.data.action.resp.ErrorID == 0) return;

                        notify_external_cancel_rejected(do_get_action_exch_id(rep.data.action.action), rep.data.action.resp.ErrorID, rep.time);
                    }

                    void notify_external_cancel_rejected(const std::string& exch_id, int error_id, uint64_t time)
                    {
                        if (exch_id.empty()) return;

                        const auto receptor = find_external_receptor(exch_id);
                        if (!receptor) return;

                        PLOUTUS_LOGW("[ftdc_td][external_cancel] cancel rejected exch_id={} error_id={}", exch_id, error_id);
                        order_result_t result;
                        result.set_exchange_id(exch_id);
                        result.set_status(order_result_t::CANCEL_REJECTED);
                        result.set_done(false);
                        result.set_timestamp(time);
                        msg_t rsp = { msg_t::ORD_STS, &result };
                        receptor->recv(rsp);
                    }

                    bool report_matches_order(const report_t& rep, const order_result_t& tracked)
                    {
                        switch (rep.type)
                        {
                            case report_t::ORDER:
                                return do_order_report_matches(rep.data.order, tracked);
                            case report_t::TRADE:
                                return do_trade_report_matches(rep.data.traded, tracked);
                            default:
                                // 报单 / 撤单应答只发给发起会话
                                return true;
                        }
                    }

                    std::string get_report_order_id(const report_t& rep)
                    {
                        switch (rep.type)
                        {
                            case report_t::TRADE:
                                return do_get_td_trade_id(rep.data.traded);

                            case report_t::ORDER:
                                return do_get_td_order_id(rep.data.order);

                            case report_t::PLACE:
                                return do_get_td_place_id(rep.data.placed.order);

                            case report_t::ACTION:
                                return do_get_td_order_id(rep.data.action.action);

                            default:
                                PLOUTUS_LOGE("[ftdc_td] get_report_order_id unknown report type={}", static_cast<int>(rep.type));
                        }
                        return std::string();
                    }

                    /* 一条回报写进在途快照：按回报种类调适配器的 do_td2proto_result，成交时维护累计均价 */
                    bool update_result(const report_t& rep, order_result_t& result)
                    {
                        // volume/cancel 是「单次回报增量」，不能继承上一事件的增量。
                        // 每个具体分支只填写本事件真正发生的成交或撤单。
                        result.set_volume(0);
                        result.set_cancel(0);

                        switch (rep.type)
                        {
                            case report_t::PLACE:
                                if (rep.data.placed.resp.ErrorID != 0)
                                {
                                    result.set_status(order_result_t::REJECT);
                                    result.set_cancel(result.remain_volume());
                                    result.set_cancel_volume(result.remain_volume());
                                    result.set_remain_volume(0);
                                    result.set_done(true);
                                }
                                else
                                {
                                    result.set_status(order_result_t::ACCEPT);
                                }
                                return do_td2proto_result(rep.data.placed.order, rep.data.placed.resp, result);

                            case report_t::TRADE:
                            {
                                const int64_t previous_filled = result.filled_volume();
                                double previous_avg = 0.0;
                                if (result.has_avg_filled_px()) previous_avg = result.avg_filled_px();

                                if (!do_td2proto_result(rep.data.traded, result)) return false;

                                // 派生适配器负责设置：
                                //   result.volume()  = 本次带符号成交量
                                //   result.price()   = 本次成交价
                                //   result.filled_volume() = 累计带符号成交量
                                // 这里统一维护累计成交均价，避免 CTP 等适配器漏填 avg_filled_px。
                                const int64_t current = result.volume();
                                if (current != 0)
                                {
                                    const int64_t filled = result.filled_volume();
                                    if (filled == 0)
                                    {
                                        result.set_avg_filled_px(0.0);
                                    }
                                    else if ((filled > 0 && previous_filled < 0) || (filled < 0 && previous_filled > 0))
                                    {
                                        result.set_avg_filled_px(result.price());
                                    }
                                    else
                                    {
                                        const double total_price = previous_avg * previous_filled + result.price() * current;
                                        result.set_avg_filled_px(total_price / filled);
                                    }
                                }
                                return true;
                            }

                            case report_t::ORDER:
                                return do_td2proto_result(rep.data.order, result);

                            case report_t::ACTION:
                                return do_td2proto_result(rep.data.action.action, rep.data.action.resp, result);

                            default:
                                PLOUTUS_LOGE("[ftdc_td] update_result unknown report type={}", static_cast<int>(rep.type));
                                return false;
                        }
                    }
                    /* 登记在途委托，local_id 写进快照。先解析单号：解析失败（抛异常）时不留跟踪项 */
                    void track_order(const std::string& order_id, const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<order_result_t>& result)
                    {
                        const uint64_t local_id = do_get_local_id(order_id);
                        result->set_local_id(local_id);
                        std::unique_lock<std::mutex> lock(mutex_);
                        if (tracked_orders_.count(order_id))
                        {
                            PLOUTUS_LOGD("[ftdc_td][place_order] duplicate order_id={} local_id={}", order_id, local_id);
                        }
                        PLOUTUS_LOGD("[ftdc_td][place_order] track order_id={} local_id={}", order_id, local_id);
                        tracked_orders_[order_id] = tracked_order_t{ local_id, result, receptor, {} };
                        order_ids_[local_id] = order_id;
                    }

                    std::shared_ptr<receptor_i> external_order_listener()
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        return external_order_receptor_.lock();
                    }

                    void add_external_receptor(const std::string& exch_id, const std::shared_ptr<receptor_i>& receptor)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        ext2receptor_[exch_id] = receptor;
                    }

                    /* 外部撤单（EXT_ABT）发起方；没有或已析构时为空 */
                    std::shared_ptr<receptor_i> find_external_receptor(const std::string& exch_id)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto it = ext2receptor_.find(exch_id);
                        return it == ext2receptor_.end() ? nullptr : it->second.lock();
                    }

                    void erase_external_receptor(const std::string& exch_id)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        ext2receptor_.erase(exch_id);
                    }

                    /* 柜台单号 → 在途委托的快照和接收者（接收者已析构时为空）；不在途时 result 为空 */
                    void find_tracked_order(const std::string& order_id, std::shared_ptr<receptor_i>& receptor, std::shared_ptr<order_result_t>& result)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto it = tracked_orders_.find(order_id);
                        if (it != tracked_orders_.end())
                        {
                            receptor = it->second.receptor.lock();
                            result = it->second.result;
                        }
                    }

                    /* 撤单用：local_id → 在途委托标识。交易所单号由回调线程持 report_mutex_ 写，读时也持它 */
                    std::optional<tracked_ref_t> find_tracked(uint64_t local_id)
                    {
                        std::lock_guard<std::mutex> report_lock(report_mutex_);
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto ord = order_ids_.find(local_id);
                        if (ord == order_ids_.end()) return std::nullopt;

                        auto it = tracked_orders_.find(ord->second);
                        if (it == tracked_orders_.end()) return std::nullopt;
                        return tracked_ref_t{ it->first, it->second.local_id, it->second.result->exchange_id() };
                    }

                    /* 外部撤单用：交易所单号 → 在途委托标识。逐个比对（在途委托不多） */
                    std::optional<tracked_ref_t> find_tracked_by_exch_id(const std::string& exch_id)
                    {
                        std::lock_guard<std::mutex> report_lock(report_mutex_);
                        std::unique_lock<std::mutex> lock(mutex_);
                        for (const auto& item : tracked_orders_)
                        {
                            if (item.second.result->exchange_id() == exch_id)
                            {
                                return tracked_ref_t{ item.first, item.second.local_id, exch_id };
                            }
                        }
                        return std::nullopt;
                    }

                    /* 委托离开在途跟踪，然后不持锁通知适配器（do_forget_order） */
                    void erase_tracked_order(const std::string& order_id)
                    {
                        uint64_t local_id = 0;
                        {
                            std::unique_lock<std::mutex> lock(mutex_);
                            auto it = tracked_orders_.find(order_id);
                            if (it == tracked_orders_.end()) return;
                            local_id = it->second.local_id;
                            tracked_orders_.erase(it);

                            // local_id 撞号时别删掉别的委托的映射
                            auto ord = order_ids_.find(local_id);
                            if (ord != order_ids_.end() && ord->second == order_id) order_ids_.erase(ord);
                        }
                        do_forget_order(local_id);
                    }

                    /* 取出并清除查询登记；同一查询只会交付一次。 */
                    bool take_pending_query(int request_id, pending_query_t& pending)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto it = pending_queries_.find(request_id);
                        if (it == pending_queries_.end()) return false;
                        pending = std::move(it->second);
                        pending_queries_.erase(it);
                        return true;
                    }

                    /* 断线：取出全部查询登记，逐个交付该种类的空结果（succeed=false）。迟到的应答找不到登记，不再交付。 */
                    void fail_pending_queries(int reason)
                    {
                        std::map<int, pending_query_t> pending;
                        {
                            std::unique_lock<std::mutex> lock(mutex_);
                            pending.swap(pending_queries_);
                        }

                        for (auto& item : pending)
                        {
                            PLOUTUS_LOGW("[ftdc_td][query] failed on disconnect kind={} id={} reason={}",
                                         static_cast<int>(item.second.query.kind()), item.first, reason);
                            auto failed = make_query_result(item.second.query, item.first);
                            deliver_query(item.second.receptor, *failed);
                        }
                    }

                    /* 把查询结果按种类推给发起方（不持锁） */
                    void deliver_query(const std::shared_ptr<receptor_i>& receptor, query_result_impt_t& data)
                    {
                        msg_t msg = { msg_t::DEPTH_STS, nullptr };
                        switch (data.type)
                        {
                            case query_result_impt_t::DEPTH:
                                msg.buf = data.depth.get();
                                break;

                            case query_result_impt_t::INSTRU:
                                msg.type = msg_t::INSTR_STS;
                                msg.buf = data.instru.get();
                                break;

                            case query_result_impt_t::COMMISS:
                                msg.type = msg_t::COMIS_STS;
                                msg.buf = data.commission.get();
                                break;

                            case query_result_impt_t::POSITION:
                                msg.type = msg_t::POS_STS;
                                msg.buf = data.position.get();
                                break;

                            case query_result_impt_t::PLACEORDER:
                                msg.type = msg_t::PLCORD_STS;
                                msg.buf = data.placeorder.get();
                                break;

                            case query_result_impt_t::CUSTOMERCAPITAL:
                                msg.type = msg_t::CUSCAP_STS;
                                msg.buf = data.customercapital.get();
                                break;
                        }

                        if (!receptor || !msg.buf)
                        {
                            PLOUTUS_LOGW("[ftdc_td][query] drop result type={} id={}", static_cast<int>(data.type), data.id);
                            return;
                        }

                        PLOUTUS_LOGD("[ftdc_td][query] done type={} id={}", static_cast<int>(data.type), data.id);
                        receptor->recv(msg);
                    }

                protected:
                    /* 进行中的查询的结果缓冲，回调往里追加；未登记、已收尾或种类不符时为空 */
                    template <typename result_t>
                    std::shared_ptr<result_t> pending_result(int request_id)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto it = pending_queries_.find(request_id);
                        return it == pending_queries_.end() ? nullptr : query_payload<result_t>(*it->second.result);
                    }

                    /* 查询成功收尾：带 succeed 的结果置 true 后交付 */
                    void finish_query(int request_id)
                    {
                        pending_query_t pending;
                        if (!take_pending_query(request_id, pending))
                        {
                            PLOUTUS_LOGW("[ftdc_td][query] finish unknown request_id={}", request_id);
                            return;
                        }

                        auto& data = *pending.result;
                        if (data.position) data.position->set_succeed(true);

                        if (data.commission) data.commission->set_succeed(true);

                        if (data.placeorder) data.placeorder->set_succeed(true);

                        if (data.customercapital) data.customercapital->set_succeed(true);
                        deliver_query(pending.receptor, data);
                    }

                    /* 查询失败（请求没发出去，或柜台应答带错误码）：丢掉已收的行，交付该种类的空结果（succeed=false） */
                    void fail_query_rsp(int request_id, int error_code)
                    {
                        pending_query_t pending;
                        if (!take_pending_query(request_id, pending))
                        {
                            PLOUTUS_LOGW("[ftdc_td][query] failed response for unknown request_id={}", request_id);
                            return;
                        }

                        PLOUTUS_LOGW("[ftdc_td][query] failed kind={} id={} error={}", static_cast<int>(pending.query.kind()), request_id, error_code);
                        auto failed = make_query_result(pending.query, request_id);
                        deliver_query(pending.receptor, *failed);
                    }

                    /* 回调收尾的常用写法：不是最后一包什么也不做；最后一包带错误码按失败交付，否则按成功交付 */
                    void complete_query(int request_id, bool last, int error_id)
                    {
                        if (!last) return;

                        if (error_id != 0)
                        {
                            fail_query_rsp(request_id, error_id);
                        }
                        else
                        {
                            finish_query(request_id);
                        }
                    }

                    /* 最近一次登录应答的副本：回调线程写，其他线程经此读 */
                    td_loginrsp_field_t login_response()
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        return login_rsp_;
                    }

                    /* 发登录请求，返回 API 的返回码；API 同步拒绝（请求没发出去）时按登录失败处理，不干等应答 */
                    int request_login()
                    {
                        set_loginreq_field(login_);
                        const int rc = phost_->ReqUserLogin(&login_, next_request_id());
                        if (rc != 0)
                        {
                            PLOUTUS_LOGE("[ftdc_td] login request not sent rc={}", rc);
                            fail_login(rc, "login request not sent");
                        }
                        return rc;
                    }

                    /* 认证 / 登录没成：叫醒还在等首次登录的 run()，推 LOGIN_FAILED */
                    void fail_login(int code, const std::string& message)
                    {
                        complete_login_attempt(false);
                        publish_session(ploutus::protobuf::td_session_t::LOGIN_FAILED, code, message);
                    }

                    int next_request_id()
                    {
                        return request_id_++;
                    }

                    /* 记下连接状态并推给监听者（不持有其他锁时调用）；trading_day 非空时换成这次登录的交易日，其余状态沿用上次的 */
                    void publish_session(const ploutus::protobuf::td_session_t::state_t state, const int code,
                                         const std::string& message, const std::string& trading_day = std::string())
                    {
                        ploutus::protobuf::td_session_t session;
                        std::shared_ptr<receptor_i> receptor;
                        {
                            std::unique_lock<std::mutex> lock(session_mutex_);
                            session_.set_state(state);
                            session_.set_code(code);
                            session_.set_message(message);
                            if (!trading_day.empty()) session_.set_trading_day(trading_day);
                            session = session_;
                            receptor = session_receptor_.lock();
                        }

                        if (receptor)
                        {
                            msg_t msg = { msg_t::TD_SESSION, &session };
                            receptor->recv(msg);
                        }

                        if (state == ploutus::protobuf::td_session_t::LOGGED_IN) wake_reconnect();
                    }

                    /* 一次认证 / 登录有了结果：叫醒还在等首次登录的 run() */
                    void complete_login_attempt(bool ok)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        login_ok_.store(ok);
                        login_done_.store(true);
                        login_cv_.notify_all();
                    }

                    virtual int  do_authenticate() { return 0; }
                    virtual bool needs_authenticate() const { return false; }
                    /* 登录应答里的交易日 YYYYMMDD，随 LOGGED_IN 推出去；柜台不给的返回空 */
                    virtual std::string do_login_trading_day(const td_loginrsp_field_t&) const { return std::string(); }

                    /*
                     * 柜台 API 断线后不会自己重连的覆盖成 true（目前是 XTP；REM 还没接入）：首次登录成功后模板起重连线程，
                     * 每次断线后在那个线程上反复调 do_reconnect，直到重新登录成功或 shutdown
                     */
                    virtual bool needs_reconnect() const { return false; }

                    /*
                     * 重连一次：重新连上前置或重新登录，结果照常经 OnFrontConnected / OnRspUserLogin 推 TD_SESSION。
                     * 在重连线程上调，不持模板的锁；返回非 0 表示请求没发出去
                     */
                    virtual int do_reconnect(td_api_t*) { return 0; }

                    /* 第 attempt 次（从 1 起）重连前等多久：1 秒起翻倍，封顶 30 秒 */
                    virtual std::chrono::milliseconds reconnect_delay(int attempt) const
                    {
                        const int shift = std::max(0, std::min(attempt - 1, 5));
                        return std::min(std::chrono::milliseconds(1000 << shift), std::chrono::milliseconds(30000));
                    }

                protected:
                    td_api_t* phost_;                          // Td API 实例
                    td_loginreq_field_t login_;                // 登录请求缓存

                private:
                    /* 当前是否已登录：重连线程据此决定还要不要再连 */
                    bool logged_in()
                    {
                        std::unique_lock<std::mutex> lock(session_mutex_);
                        return session_.has_state() && session_.state() == ploutus::protobuf::td_session_t::LOGGED_IN;
                    }

                    /* 断线后要重连：记下请求并叫醒重连线程（没有重连线程的柜台只记个标志） */
                    void request_reconnect()
                    {
                        {
                            std::lock_guard<std::mutex> lock(reconnect_mutex_);
                            reconnect_wanted_ = true;
                        }
                        reconnect_cv_.notify_all();
                    }

                    /* 登录成功 / shutdown 后叫醒正在等下一次重连的线程；先持一下锁，状态变化才不会漏在它检查完、睡下之前 */
                    void wake_reconnect()
                    {
                        {
                            std::lock_guard<std::mutex> lock(reconnect_mutex_);
                        }
                        reconnect_cv_.notify_all();
                    }

                    /*
                     * 重连线程：每次断线后先等一个间隔再连，没登录上就按 reconnect_delay 拉长间隔再试，直到 LOGGED_IN 或 shutdown。
                     * 调 do_reconnect 时不持 reconnect_mutex_：登录回调会推 LOGGED_IN 叫醒这里
                     */
                    void reconnect_loop()
                    {
                        std::unique_lock<std::mutex> lock(reconnect_mutex_);
                        while (!shut_down_)
                        {
                            reconnect_cv_.wait(lock, [this] { return shut_down_.load() || reconnect_wanted_; });
                            reconnect_wanted_ = false;

                            int attempt = 0;
                            while (!shut_down_ && !logged_in())
                            {
                                if (reconnect_cv_.wait_for(lock, reconnect_delay(attempt + 1),
                                        [this] { return shut_down_.load() || logged_in(); }))
                                {
                                    break;
                                }

                                ++attempt;
                                lock.unlock();
                                PLOUTUS_LOGW("[ftdc_td] reconnect attempt={} front={}", attempt, ip_.c_str());
                                const int rc = do_reconnect(phost_);
                                if (rc != 0)
                                {
                                    PLOUTUS_LOGW("[ftdc_td] reconnect request not sent attempt={} rc={}", attempt, rc);
                                }
                                lock.lock();
                            }

                            if (attempt != 0 && logged_in())
                            {
                                PLOUTUS_LOGI("[ftdc_td] reconnected attempts={} front={}", attempt, ip_.c_str());
                            }
                        }
                    }

                    /* 首次登录没成：释放柜台 API 并抛异常（构造失败） */
                    [[noreturn]] void abort_run(const char* reason)
                    {
                        if (phost_)
                        {
                            phost_->Release();
                            phost_ = nullptr;
                        }
                        throw std::runtime_error(reason);
                    }

                    /* shutdown 时停重连线程（shut_down_ 已置位） */
                    void stop_reconnect()
                    {
                        wake_reconnect();
                        if (reconnect_thread_.joinable()) reconnect_thread_.join();
                    }

                    std::mutex mutex_;                         // 护模板自己的在途委托表、查询登记、登录应答；适配器用自己的锁
                    std::atomic<int> request_id_{ 0 };         // 请求号（nRequestID），每个 Req* 取一个
                    td_loginrsp_field_t login_rsp_{};          // 最近一次登录应答；适配器经 login_response() 取副本
                    int resume_;                               // 公有流续传方式；私有流默认同它，见 private_topic_resume()
                    std::string ip_;                           // 前置地址
                    std::mutex plc_mutex_;                     // 下单 API 串行化
                    std::mutex abt_mutex_;                     // 撤单 API 串行化
                    std::condition_variable login_cv_;         // run() 等首次登录有结果
                    std::atomic<bool> login_ok_{ false };      // 最近一次认证 / 登录是否成功
                    std::atomic<bool> login_done_{ false };    // 首次登录已有结果（成功或失败）
                    std::atomic<bool> shut_down_{ false };     // 见 shutdown()
                    std::unordered_map<std::string, tracked_order_t> tracked_orders_;  // 柜台单号 → 在途委托
                    std::unordered_map<uint64_t, std::string> order_ids_;              // local_id → 柜台单号
                    std::unordered_map<std::string, std::weak_ptr<receptor_i>> ext2receptor_;  // 交易所单号 → 外部撤单发起方
                    std::weak_ptr<receptor_i> external_order_receptor_;                // 外部委托监听者（Ts）
                    std::mutex session_mutex_;                                         // 只护 session_ / session_receptor_
                    ploutus::protobuf::td_session_t session_;                          // 最近一次连接状态
                    std::weak_ptr<receptor_i> session_receptor_;                       // 连接状态监听者（Ts）
                    std::mutex reconnect_mutex_;                                       // 只护 reconnect_wanted_，配 reconnect_cv_
                    std::condition_variable reconnect_cv_;                             // 断线、登录成功、shutdown 时叫醒重连线程
                    bool reconnect_wanted_ = false;                                    // 还没处理的断线
                    std::thread reconnect_thread_;                                     // 重连线程（needs_reconnect() 的柜台才有）
                    std::map<int, pending_query_t> pending_queries_;                   // 请求号 → 进行中的查询
                    std::mutex report_mutex_;                  // 回报更新在途快照，与撤单前读快照里的交易所单号串行
            };
        }
    }
}

#endif
