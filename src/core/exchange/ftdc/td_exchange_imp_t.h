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
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <mutex>
#include <string>
#include <chrono>
#include <atomic>
#include <stdexcept>
#include <functional>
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

static const char * const _TDLOG = "[TD]: ";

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

            /** CTP OrderRef：前导空格 + 十进制序号，与 do_proto2td_order 生成格式一致。 */
            inline uint64_t parse_order_ref_id(const std::string& order_ref)
            {
                const auto start = order_ref.find_first_not_of(' ');
                if (start == std::string::npos)
                {
                    return 0;
                }
                return std::stoull(order_ref.substr(start), nullptr, 10);
            }

            template <typename td_input_order_field_t>
            struct order_traits
            {
                template <typename login_t>
                static void from_login(td_input_order_field_t& order, const login_t& login)
                {
                    strcpy(order.UserID, login.UserID);
                    strcpy(order.BrokerID, login.BrokerID);
                    strcpy(order.InvestorID, login.UserID);
                }
            };

            template <typename td_input_order_field_t, typename td_rsp_field_t, typename td_trade_field_t, typename td_order_field_t, typename td_input_order_action_t>
            struct report_handle_t
            {
                report_handle_t() = default;
                report_handle_t(const td_input_order_field_t& order, const td_rsp_field_t& resp, uint64_t now)
                : time(now)
                {
                    type = PLACE;
                    data.placed = { order, resp };
                }

                report_handle_t(const td_trade_field_t& trade, uint64_t now)
                : time(now)
                {
                    type = TRADE;
                    data.traded = trade;
                }

                report_handle_t(const td_order_field_t& order)
                {
                    type = ORDER;
                    data.order = order;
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
                            uint64_t time;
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
                                typedef report_handle_t<td_input_order_field_t, td_rsp_field_t, td_trade_field_t, td_order_field_t, td_input_order_action_t> report_t;

                                static td_api_t* _create_phost()
                                {
                                    return td_api_t::CreateFtdcTraderApi();
                                }

                                void handle(const report_t& r)
                                {
                                    std::shared_ptr<receptor_i> receptor;
                                    std::shared_ptr<order_result_t> result;
                                    const std::string local_id = do_get_td_id(r);

                                    do_find_order_and_result(local_id, receptor, result);
                                    if (result)
                                    {
                                        PLOUTUS_LOGD("{} [handle_report] handle internal report local_id {}", _TDLOG, local_id);
                                        if (!receptor)
                                        {
                                            PLOUTUS_LOGW("{} [handle_report] receptor expired local_id {}", _TDLOG, local_id);
                                            if (result->done())
                                            {
                                                do_erase_order_and_result(local_id);
                                            }
                                            return;
                                        }

                                        if (!do_td2proto_result(r, *result))
                                        {
                                            return;
                                        }
                                        result->set_timestamp(r.time);
                                        msg_t rsp = { msg_t::ORD_STS, result.get() };
                                        receptor->recv(rsp);

                                        if (!result->done())
                                        {
                                            PLOUTUS_LOGD("{} [handle_report] Order {} is not done yet.", _TDLOG, local_id);
                                            return;
                                        }
                                        PLOUTUS_LOGD("{} [handle_report] Order {} is done for {}", _TDLOG, local_id,
                                        result->status() == order_result_t::REJECT ? "rejected." : (result->status() == order_result_t::CANCEL ? "canceled." : "filled."));
                                        do_erase_order_and_result(local_id);
                                        return;
                                    }

                                    // TD cannot find local_id, try exch_id(from external cancel)
                                    if (r.type != report_t::ORDER)
                                    {
                                        return;
                                    }

                                    const std::string exch_id = do_get_exch_id(r);
                                    do_find_external_receptor(exch_id, receptor);
                                    if (!receptor)
                                    {
                                        PLOUTUS_LOGW("{} [handle_report] Order {}/{} is not known.", _TDLOG, local_id, exch_id);
                                        return;
                                    }

                                    result.reset(new order_result_t);
                                    PLOUTUS_LOGD("{} [handle_report] handle external report {}/{}", _TDLOG, local_id, exch_id);

                                    get_result_from_td(r.data.order, *result);
                                    result->set_timestamp(r.time);
                                    msg_t rsp = { msg_t::ORD_STS, result.get() };
                                    receptor->recv(rsp);

                                    if (!result->done())
                                    {
                                        PLOUTUS_LOGD("{} [handle_report] Order {}/{} is not done yet.", _TDLOG, local_id, exch_id);
                                        return;
                                    }
                                    PLOUTUS_LOGI("{} [handle_report] Order {}/{} is done for {}", _TDLOG, local_id, exch_id,
                                    result->status() == order_result_t::REJECT ? "rejected." : (result->status() == order_result_t::CANCEL ? "canceled." : "filled."));
                                    do_erase_external_receptor(exch_id);
                                }

                            public:
                                virtual void OnRspOrderAction(td_input_order_action_t* pInputAction, td_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                                {
                                    if (!pInputAction || !pRspInfo)
                                    {
                                        PLOUTUS_LOGE("{} OnRspOrderAction: null pInputAction or pRspInfo requestID={}", _TDLOG, nRequestID);
                                        return;
                                    }

                                    if (do_handle_action())
                                    {
                                        auto now = calendar_time_t::local_time().nano_since_epoch();
                                        handle(report_t(*pInputAction, *pRspInfo, now));
                                    }

                                    if (pRspInfo->ErrorID != 0) 
                                    {
                                        PLOUTUS_LOGI("{} Error code {} Error msg {}",
                                        _TDLOG, pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                                    }
                                    else 
                                    {
                                        PLOUTUS_LOGI("Correct");
                                    }
                                }

                                virtual void OnRspOrderInsert(td_input_order_field_t* pInputOrder, td_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override final
                                {
                                    if (!pInputOrder || !pRspInfo)
                                    {
                                        PLOUTUS_LOGE("{} OnRspOrderInsert: null pInputOrder or pRspInfo requestID={}", _TDLOG, nRequestID);
                                        return;
                                    }
                                    auto now = calendar_time_t::local_time().nano_since_epoch();
                                    handle(report_t(*pInputOrder, *pRspInfo, now));
                                }

                                virtual void OnRtnTrade(td_trade_field_t* pTrade) override final
                                {
                                    if (!pTrade)
                                    {
                                        PLOUTUS_LOGW("{} OnRtnTrade: null pTrade", _TDLOG);
                                        return;
                                    }
                                    auto now = calendar_time_t::local_time().nano_since_epoch();
                                    handle(report_t(*pTrade, now));
                                }

                                virtual void OnRtnOrder(td_order_field_t* pOrder) override final
                                {
                                    if (!pOrder)
                                    {
                                        PLOUTUS_LOGW("{} OnRtnOrder: null pOrder", _TDLOG);
                                        return;
                                    }
                                    handle(report_t(*pOrder));
                                }

                                virtual void OnFrontConnected() override
                                {
                                    PLOUTUS_LOGI("{} Server is connected - login (broker & user): {} & {}", _TDLOG, login_.BrokerID, login_.UserID);
                                    if (needs_authenticate())
                                    {
                                        do_authenticate();
                                    }
                                    else
                                    {
                                        on_front_connected();
                                    }
                                }

                                virtual void OnRspUserLogin(td_loginrsp_field_t* pRspUserLogin, td_rsp_field_t* pRspInfo, int nRequestID, bool bIsLast) override
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    const bool ok = (pRspInfo) && (pRspInfo->ErrorID == 0);
                                    if (ok && pRspUserLogin)
                                    {
                                        login_rsp_ = *pRspUserLogin;
                                        PLOUTUS_LOGI("{} Loggin succeeds.", _TDLOG);
                                    }
                                    else
                                    {
                                        PLOUTUS_LOGE("{} Loggin Failed: Error Code -{} Error Message -{} ",
                                        _TDLOG, pRspInfo ? pRspInfo->ErrorID : -1, pRspInfo ? pRspInfo->ErrorMsg : "null pRspInfo");
                                    }
                                    cmd_success_.store(ok);
                                    login_finished_.store(true);
                                    cmd_cv_.notify_all();
                                }
                
                                void OnRtnQueryResult(std::shared_ptr<query_result_impt_t>& data)
                                {
                                    std::shared_ptr<receptor_i> receptor;
                                    do_find_and_change_query(receptor, data);
                                    if (!receptor)
                                    {
                                        PLOUTUS_LOGW("Query is not known.");
                                        return;
                                    }

                                    if(data->type == query_result_impt_t::DEPTH)
                                    {
                                        msg_t ret = { msg_t::DEPTH_STS, data->depth.get() }; 
                                        receptor->recv(ret);
                                        PLOUTUS_LOGD("Query DEPTH {} is done", data->id);
                                    }
                                    else if(data->type == query_result_impt_t::INSTRU)
                                    {
                                        msg_t ret = { msg_t::INSTR_STS, data->instru.get() }; 
                                        receptor->recv(ret);
                                        PLOUTUS_LOGD("Query INSTRU {} is done", data->id);
                                    }
                                    else if(data->type == query_result_impt_t::COMMISS)
                                    {
                                        if (!data->commission)
                                        {
                                            PLOUTUS_LOGW("Query Comiss {} missing payload", data->id);
                                        }
                                        else if (!data->commission->succeed())
                                        {
                                            PLOUTUS_LOGW("Query Comiss {} is failed", data->id);
                                        }
                                        else
                                        {
                                            PLOUTUS_LOGD("Query {} is done", data->id);
                                        }

                                        if (data->commission)
                                        {
                                            msg_t ret = { msg_t::COMIS_STS, data->commission.get() };
                                            receptor->recv(ret);
                                        }
                                    }
                                    else if(data->type == query_result_impt_t::POSITION)
                                    {
                                        msg_t ret = { msg_t::POS_STS, data->position.get() };
                                        //msg_t ret = { msg_t::POS_STS, new query_position_t() };
                                        receptor->recv(ret);
                                        //PLOUTUS_LOGD("Query Position {} is done", data->id); 
                                    }
                                    else if(data->type == query_result_impt_t::PLACEORDER)
                                    {
                                        msg_t ret = { msg_t::PLCORD_STS, data->placeorder.get() }; 
                                        receptor->recv(ret);
                                        PLOUTUS_LOGD("Query Place Order {} is done", data->id); 
                                    }
                                    else if(data->type == query_result_impt_t::CUSTOMERCAPITAL)
                                    {
                                        msg_t ret = { msg_t::CUSCAP_STS, data->customercapital.get() }; 
                                        receptor->recv(ret);
                                        PLOUTUS_LOGD("Query Customer Capital {} is done", data->id); 
                                    }
                                    else
                                    {
                                        PLOUTUS_LOGE("{} OnRtnQueryResult: unknown query type {}", _TDLOG, static_cast<int>(data->type));
                                    }
                                    que2receptor_.erase(data->id);
                                    que2result_.erase(data->id);
                                    que2query_.erase(data->id);
                                }

                                void run()
                                {
                                    typedef typename function_first_param<decltype(&td_api_t::SubscribePrivateTopic)>::type tert_t;
                                    phost_->RegisterSpi(this);
                                    PLOUTUS_LOGI("Connect to TD server: {}", ip_.c_str());
                                    phost_->RegisterFront(const_cast<char *>(&ip_[0]));
                                    phost_->SubscribePublicTopic(static_cast<tert_t>(resume_));
                                    phost_->SubscribePrivateTopic(static_cast<tert_t>(resume_));
                                    phost_->Init();

                                    std::unique_lock<std::mutex> lock(mutex_);
                                    if (!cmd_cv_.wait_for(lock, std::chrono::seconds(30), [this] { return login_finished_.load(); }))
                                    {
                                        if (phost_) 
                                        {
                                            phost_->Release();
                                            phost_ = nullptr;
                                        }
                                        throw std::runtime_error("td_exchange_imp_t: login timeout");
                                    }

                                    if (!cmd_success_.load())
                                    {
                                        PLOUTUS_LOGE("TD login failed");
                                        if (phost_) {
                                            phost_->Release();
                                            phost_ = nullptr;
                                        }
                                        throw std::runtime_error("td_exchange_imp_t: login failed");
                                    }
                                }

                                td_exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, int resume, td_api_t* phost, bool run_now = true)
                                : request_id_(0), phost_(phost), ip_(ip), cmd_success_(false), login_finished_(false), resume_(resume)
                                {
                                    strcpy_s(login_.UserID, user.c_str());
                                    strcpy_s(login_.BrokerID, broker.c_str());
                                    strcpy_s(login_.Password, password.c_str());
                                    if (run_now)
                                    {
                                        run();
                                    }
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
                                    if (phost_)
                                    {
                                        phost_->Release();
                                        phost_ = nullptr;
                                    }
                                }

                                void send(msg_t& req, std::shared_ptr<receptor_i> receptor)
                                {
                                    if (req.type == msg_t::PLC_ORD)
                                    {
                                        td_input_order_field_t order;
                                        memset(&order, 0, sizeof(order));
                                        place_order_t& place_order = *static_cast<place_order_t*>(req.buf);

                                        order_traits<td_input_order_field_t>::from_login(order, login_);
                                        std::shared_ptr<order_result_t> result(new order_result_t);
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

                                        if (place_order.has_logical_id()) 
                                        {
                                            result->set_logical_id(place_order.logical_id());
                                        }

                                        msg_t rsp = { msg_t::ORD_STS, result.get()};
                                        std::string id;
                                        {
                                            /* make sure first order id is placed first */
                                            std::unique_lock<std::mutex> lock(plc_mutex_);
                                            id = do_proto2td_order(place_order, order);
                                            PLOUTUS_LOGD("[td] adding to map with id = {}", id);
                                            result->set_local_id(do_add_order_and_result(id, receptor, result));
                                            receptor->recv(rsp);
                                            phost_->ReqOrderInsert(&order, next_request_id());
                                        }
                                        PLOUTUS_LOGD("{} [place_order] Order {} placed: at price of {} and volume of {}", _TDLOG, id, place_order.price(), place_order.volume());
                                    }
                                    else if (req.type == msg_t::BAT_PLC_ORD)
                                    {
                                        batch_place_order_t& batch_place_order = *static_cast<batch_place_order_t *>(req.buf);
                                        //int order_count = batch_place_order.order_count();
                                        int order_count = batch_place_order.order_list_size();
                                        auto order_list = batch_place_order.order_list();
                                        PLOUTUS_LOGD("[wind td] batch debug 1 {}", order_count);
                                        std::vector<std::shared_ptr<td_input_order_field_t>> phost_order_list;

                                        for (int i = 0; i < order_count; ++i) 
                                        {
                                            place_order_t place_order = batch_place_order.order_list(i);
                                            PLOUTUS_LOGD("[wind td] batch debug 2 {}", place_order.timestamp());
                                            PLOUTUS_LOGD("[wind td] batch debug 3 {}", place_order.contract());
                                            PLOUTUS_LOGD("[wind td] batch debug 4 {}", place_order.price());
                                            PLOUTUS_LOGD("[wind td] batch debug 5 {}", place_order.volume());
                                            std::shared_ptr<td_input_order_field_t> order(new td_input_order_field_t);
                                            //memset(order, 0, sizeof(*order));
                                            order_traits<td_input_order_field_t>::from_login(*order, login_);
                                            std::shared_ptr<order_result_t> result(new order_result_t);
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

                                            if (place_order.has_logical_id()) 
                                            {
                                                result->set_logical_id(place_order.logical_id());
                                            }
                                            msg_t rsp = { msg_t::ORD_STS, result.get()};
                                            std::string id;
                                            {
                                                /* make sure first order id is placed first */
                                                std::unique_lock<std::mutex> lock(plc_mutex_);
                                                id = do_proto2td_order(place_order, *order);
                                                PLOUTUS_LOGD("[td] adding to map with id = {}", id);
                                                result->set_local_id(do_add_order_and_result(id, receptor, result)); 
                                                receptor->recv(rsp);
                                                //phost_->ReqOrderInsert(&order, request_id_++);
                                            }
                                            phost_order_list.push_back(order);
                                            PLOUTUS_LOGD("{} [place_order] Order {} placed: at price of {} and volume of {}", _TDLOG, id, place_order.price(), place_order.volume());
                                        }
                                        do_batch_place_order_action(phost_order_list, phost_);
                                    }
                                    else if (req.type == msg_t::EXT_ABT)
                                    {
                                        td_input_order_action_t action;
                                        memset(&action, 0, sizeof(action));
                                        cancel_order_t& cancel_order = *static_cast<cancel_order_t *>(req.buf);

                                        order_traits<td_input_order_action_t>::from_login(action, login_);
                                        if (cancel_order.exchange_id() == "")
                                        {
                                            PLOUTUS_LOGW("{} [external_cancel] CANNOT cancel empty exch_id", _TDLOG);
                                            return;
                                        }
                                        auto exch_id = do_format_exch_id(cancel_order.exchange_id());
                                        cancel_order.set_exchange_id(exch_id);

                                        std::shared_ptr<order_result_t> result;
                                        do_find_result(exch_id, result);
                                        if(result)
                                        {
                                            // cancel an order in existing map
                                            // receptor should be in map
                                            PLOUTUS_LOGD("{} [external_cancel] reconnect exch_id {} local_id {}", _TDLOG, exch_id, result->local_id());
                                            cancel_order.set_local_id(result->local_id());
                                        }
                                        else
                                        {
                                            PLOUTUS_LOGD("{} [external_cancel] add external receptor {}", _TDLOG, exch_id);
                                            do_add_external_receptor(exch_id, receptor);
                                        }

                                        {
                                            std::unique_lock<std::mutex> lock(abt_mutex_);
                                            do_proto2td_action(login_rsp_, cancel_order, action);
                                            phost_->ReqOrderAction(&action, next_request_id());
                                        }
                                        PLOUTUS_LOGD("{} [exteranl_cancel] cancel placed exch_id {}.", _TDLOG, exch_id);
                                    }
                                    else if (req.type == msg_t::ABT_ORD)
                                    {
                                        td_input_order_action_t action;
                                        memset(&action, 0, sizeof(action));
                                        order_traits<td_input_order_action_t>::from_login(action, login_);
                                        cancel_order_t& cancel_order = *static_cast<cancel_order_t*>(req.buf);

                                        std::shared_ptr<order_result_t> result;
                                        do_find_result(cancel_order.local_id(), result);
                                        if (result)
                                        {
                                            cancel_order.set_exchange_id(result->exchange_id());
                                        }
                                        else
                                        {
                                            PLOUTUS_LOGE("{} [cancel_order] CANNOT find local_id {}", _TDLOG, cancel_order.local_id());
                                            return;
                                        }

                                        {
                                            std::unique_lock<std::mutex> lock(abt_mutex_);
                                            do_proto2td_action(login_rsp_, cancel_order, action);
                                            phost_->ReqOrderAction(&action, next_request_id());
                                        }
                                        PLOUTUS_LOGD("{} [cancel_order] cancel placed local_id {}.", _TDLOG, cancel_order.local_id());
                                    }
                                    else if (req.type == msg_t::QUE_ORD)
                                    {
                                        query_order_t& query_order = *static_cast<query_order_t*>(req.buf);
                                        std::shared_ptr<query_result_impt_t> result(new query_result_impt_t);
                                        const int tmp_id = next_request_id();
                                        result->id = std::to_string(tmp_id);
                                        que2receptor_[result->id] = receptor;
                                        que2result_[result->id] = result;
                                        que2query_[result->id] = query_order;

                                        const int send_rc = do_query_action_with_id(query_order, phost_, tmp_id);
                                        if (send_rc != 0)
                                        {
                                            fail_query_send(query_order, tmp_id, send_rc);
                                        }
                                    }
                                    else if (req.type == msg_t::MONEY_TRANS_ORD)
                                    {
                                        money_transfer_t& money_trans_order = *static_cast<money_transfer_t*>(req.buf);
                                        do_money_trans_action(money_trans_order, phost_);
                                    }
                                    else
                                    {
                                        PLOUTUS_LOGE("{} send: unknown msg type {}", _TDLOG, static_cast<int>(req.type));
                                    }
                                }
                            protected:
                                template <typename td_offsetflag_t>
                                static td_offsetflag_t do_proto2td_offsetflag(const place_order_t& order, const td_offsetflag_t& OPEN, const td_offsetflag_t& CLOSE, const td_offsetflag_t& CLOSETODAY, const td_offsetflag_t& CLOSEYESTERDAY)
                                {
                                    if (order.direction() == place_order_t::OPEN)
                                    {
                                        return OPEN;
                                    }
                                    else if (order.direction() == place_order_t::CLOSE)
                                    {
                                        return CLOSE;
                                    }
                                    else if (order.direction() == place_order_t::CLOSE_TODAY)
                                    {
                                        return CLOSETODAY;
                                    }
                                    else if (order.direction() == place_order_t::CLOSE_YESTERDAY)
                                    {
                                        return CLOSEYESTERDAY;
                                    }
                                    return 0;
                                }

                                template <typename td_timecond_t>
                                static td_timecond_t do_proto2td_timecond(const place_order_t& order, const td_timecond_t& IOC, const td_timecond_t& GFD)
                                {
                                    if (order.time_condition() == place_order_t::IOC)
                                    {
                                        return IOC;
                                    }
                                    else if (order.time_condition() == place_order_t::GFD)
                                    {
                                        return GFD;
                                    }
                                    return 0;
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

                                virtual std::string do_query_action(query_order_t& from, td_api_t* to)
                                {
                                    return "";
                                }

                                virtual void do_money_trans_action(money_transfer_t& money_trans_order, td_api_t* to)
                                {
                                    return;
                                }

                                virtual void do_batch_place_order_action(std::vector<std::shared_ptr<td_input_order_field_t>> order_list, td_api_t* to)
                                {
                                    return;
                                }

                                virtual int do_query_action_with_id(query_order_t& from, td_api_t* to, int id)
                                {
                                    (void)from;
                                    (void)to;
                                    (void)id;
                                    return -1;
                                }

                                virtual std::string do_get_td_trade_id(const td_trade_field_t& trade) = 0;
                                virtual std::string do_get_td_order_id(const td_order_field_t& order) = 0;
                                virtual std::string do_get_exch_order_id(const td_order_field_t& order) = 0;
                                virtual std::string do_get_td_place_id(const td_input_order_field_t& order) = 0;
                                virtual std::string do_proto2td_order(const place_order_t& from, td_input_order_field_t& to) = 0;
                                virtual void do_proto2td_action(const td_loginrsp_field_t& rsp, const cancel_order_t& from, td_input_order_action_t& to) = 0;

                                virtual std::string do_get_td_order_id(const td_input_order_action_t& action)
                                {
                                    return "";
                                }

                                virtual bool do_td2proto_result(const td_trade_field_t& trade, order_result_t& result) = 0;
                                virtual bool do_td2proto_result(const td_order_field_t& order, order_result_t& result) = 0;
                                virtual bool do_td2proto_result(const td_input_order_field_t& order, const td_rsp_field_t& resp, order_result_t& result) = 0;

                                virtual bool do_td2proto_result(const td_input_order_action_t& action, const td_rsp_field_t& resp, order_result_t& result)
                                {
                                    return true;
                                }

                                virtual void get_result_from_td(const td_order_field_t& order, order_result_t& result)
                                {
                                    return;
                                }

                                virtual bool do_handle_action()
                                {
                                    return false;
                                }

                                virtual std::string do_format_exch_id(const std::string& exch_id)
                                {
                                    return exch_id;
                                }

                            private:
                                std::string do_get_exch_id(const report_t& r)
                                {
                                    return do_get_exch_order_id(r.data.order);
                                }

                                std::string do_get_td_id(const report_t& r)
                                {
                                    switch (r.type)
                                    {
                                        case report_t::PLACE:
                                        return do_get_td_place_id(r.data.placed.order);
                                        case report_t::TRADE:
                                        return do_get_td_trade_id(r.data.traded);
                                        case report_t::ORDER:
                                        return do_get_td_order_id(r.data.order);
                                        case report_t::ACTION:
                                        return do_get_td_order_id(r.data.action.action);
                                        default:
                                        PLOUTUS_LOGE("{} do_get_td_id: unknown report type {}", _TDLOG, static_cast<int>(r.type));
                                    }
                                    return std::string();
                                }

                                bool do_td2proto_result(const report_t& r, order_result_t& result)
                                {
                                    switch (r.type)
                                    {
                                        case report_t::PLACE:
                                        if (r.data.placed.resp.ErrorID != 0)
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
                                        return do_td2proto_result(r.data.placed.order, r.data.placed.resp, result);

                                        case report_t::TRADE:
                                        return do_td2proto_result(r.data.traded, result);

                                        case report_t::ORDER:
                                        return do_td2proto_result(r.data.order, result);

                                        case report_t::ACTION:
                                        return do_td2proto_result(r.data.action.action, r.data.action.resp, result);

                                        default:
                                        PLOUTUS_LOGE("{} do_td2proto_result: unknown report type {}", _TDLOG, static_cast<int>(r.type));
                                        return false;
                                    }
                                }
                                /**
                                 * @return number id
                                */
                                uint64_t do_add_order_and_result(const std::string& id, const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<order_result_t>& result)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    PLOUTUS_LOGD("[td] adding to map with external id = {}", id);
                                    ord2result_[id] = result;
                                    ord2receptor_[id] = receptor;
                                    auto num_id = parse_order_ref_id(id);
                                    id2ord_[num_id] = id;
                                    return num_id;
                                }

                                void do_add_external_receptor(const std::string& exch_id, const std::shared_ptr<receptor_i>& receptor)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    ext2receptor_[exch_id] = receptor;
                                }

                                void do_find_external_receptor(const std::string& exch_id, std::shared_ptr<receptor_i>& receptor)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    auto it = ext2receptor_.find(exch_id);
                                    if (it != ext2receptor_.end())
                                    {
                                        receptor = (*it).second.lock();
                                    }
                                }

                                void do_find_order_and_result(const std::string& id, std::shared_ptr<receptor_i>& receptor, std::shared_ptr<order_result_t>& result)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    auto it = ord2receptor_.find(id);
                                    if (it != ord2receptor_.end())
                                    {
                                        receptor = (*it).second.lock();
                                        auto rit = ord2result_.find(id);
                                        if (rit != ord2result_.end())
                                        {
                                            result = rit->second;
                                        }
                                        else
                                        {
                                            PLOUTUS_LOGE("{} [find_order] receptor exists but no result local_id={}", _TDLOG, id);
                                            return;
                                        }
                                    }
                                }

                                void do_find_result(const std::string& exch_id, std::shared_ptr<order_result_t>& result)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    for (auto it : ord2result_)
                                    {
                                        auto r = it.second;
                                        if (r->exchange_id() == exch_id)
                                        {
                                            result = r;
                                            return;
                                        }
                                    }
                                    return;
                                }

                                void do_find_result(uint64_t id, std::shared_ptr<order_result_t>& result)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    auto ord_it = id2ord_.find(id);
                                    if (ord_it == id2ord_.end())
                                    {
                                        return;
                                    }

                                    auto it = ord2result_.find((*ord_it).second);
                                    if (it != ord2result_.end())
                                    {
                                        result = (*it).second;
                                    }
                                    return;
                                }

                                void do_erase_order_and_result(const std::string& id)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    ord2receptor_.erase(id);
                                    ord2result_.erase(id);
                                    auto num_id = parse_order_ref_id(id);
                                    id2ord_.erase(num_id);
                                }

                                void do_find_and_change_query(std::shared_ptr<receptor_i>& receptor, std::shared_ptr<query_result_impt_t>& result)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    auto it = que2receptor_.find(result->id);
                                    if (it != que2receptor_.end())
                                    {
                                        receptor = (*it).second;
                                    }
                                    auto it2 = que2result_.find(result->id);
                                    if(it2 != que2result_.end())
                                    {
                                        it2->second = result;
                                    }        
                                }

                                void do_erase_external_receptor(const std::string& exch_id)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    ext2receptor_.erase(exch_id);
                                }

                                /** 子类可覆盖：查询失败/取消时清理按 request_id 暂存的 SPI 缓冲。 */
                                virtual void clear_pending_query_context(int /*request_id*/) {}

                                void fail_query_send(const query_order_t& query, int id, int error_code)
                                {
                                    clear_pending_query_context(id);
                                    std::shared_ptr<query_result_impt_t> data(new query_result_impt_t);
                                    data->id = std::to_string(id);

                                    switch (query.kind())
                                    {
                                        case query_order_t::DEPTH:
                                        data->type = query_result_impt_t::DEPTH;
                                        data->depth.reset(new query_depth_result);
                                        data->depth->set_id(data->id);
                                        break;
                                        case query_order_t::INSTR:
                                        data->type = query_result_impt_t::INSTRU;
                                        data->instru.reset(new query_instrument_result);
                                        break;
                                        case query_order_t::COMMISS:
                                        data->type = query_result_impt_t::COMMISS;
                                        data->commission.reset(new query_commission_result);
                                        data->commission->set_contract(query.contract());
                                        data->commission->set_succeed(false);
                                        break;
                                        case query_order_t::POSITION:
                                        data->type = query_result_impt_t::POSITION;
                                        data->position.reset(new query_position_t);
                                        data->position->set_succeed(false);
                                        break;
                                        case query_order_t::PLACEORDER:
                                        data->type = query_result_impt_t::PLACEORDER;
                                        data->placeorder.reset(new query_placeorder_t);
                                        break;
                                        case query_order_t::CUSTOMERCAPITAL:
                                        data->type = query_result_impt_t::CUSTOMERCAPITAL;
                                        data->customercapital.reset(new query_customercapital_t);
                                        data->customercapital->set_succeed(false);
                                        break;
                                        default:
                                        {
                                            PLOUTUS_LOGW("{} fail_query_send: unsupported query kind {} id={}", _TDLOG, static_cast<int>(query.kind()), id);
                                            std::unique_lock<std::mutex> lock(mutex_);
                                            que2receptor_.erase(data->id);
                                            que2result_.erase(data->id);
                                            que2query_.erase(data->id);
                                            return;
                                        }
                                    }

                                    PLOUTUS_LOGE("{} query send failed kind={} id={} error={}", _TDLOG, static_cast<int>(query.kind()), id, error_code);
                                    OnRtnQueryResult(data);
                                }

                            protected:
                                void fail_query_rsp(int request_id, int error_code)
                                {
                                    const std::string id = std::to_string(request_id);
                                    query_order_t query;
                                    {
                                        std::unique_lock<std::mutex> lock(mutex_);
                                        auto it = que2query_.find(id);
                                        if (it == que2query_.end())
                                        {
                                            PLOUTUS_LOGW("{} fail_query_rsp: unknown request_id={}", _TDLOG, request_id);
                                            return;
                                        }
                                        query = it->second;
                                    }
                                    fail_query_send(query, request_id, error_code);
                                }

                                virtual void on_front_connected()
                                {
                                    set_loginreq_field(login_);
                                    phost_->ReqUserLogin(&login_, next_request_id());
                                }

                                int next_request_id()
                                {
                                    return request_id_++;
                                }

                                void complete_login_attempt(bool ok)
                                {
                                    std::unique_lock<std::mutex> lock(mutex_);
                                    cmd_success_.store(ok);
                                    login_finished_.store(true);
                                    cmd_cv_.notify_all();
                                }

                                virtual int  do_authenticate() { return 0; }
                                virtual bool needs_authenticate() const { return false; }

                            protected:
                                std::mutex mutex_;
                                td_api_t* phost_;                          // Td API 实例
                                std::atomic<int> request_id_;              // CTP nRequestID；Req* 递增，与 API int 一致
                                td_loginreq_field_t login_;                // 登录请求缓存
                                td_loginrsp_field_t login_rsp_;            // 登录应答缓存

                            private:
                                int resume_;                               // 断线重连后 Resume 计数
                                std::string ip_;                           // 前置地址
                                std::mutex plc_mutex_;                     // 下单 API 串行化
                                std::mutex abt_mutex_;                     // 撤单 API 串行化
                                std::condition_variable cmd_cv_;           // 同步等待 OnRsp* 回调
                                std::atomic<bool> cmd_success_;
                                std::atomic<bool> login_finished_;
                                std::map<uint64_t,std::string> id2ord_;    // 本地 local_id → 柜台 OrderRef/ExchangeID
                                std::map<std::string,query_order_t> que2query_;  // 查询 id → 原始请求
                                std::map<std::string,std::weak_ptr<receptor_i>> ord2receptor_;  // OrderRef → 策略 receptor（weak）
                                std::map<std::string,std::weak_ptr<receptor_i>> ext2receptor_;  // ExchangeID → receptor（回报路由）
                                std::map<std::string,std::shared_ptr<order_result_t>> ord2result_;  // OrderRef → 在途回报快照
                                std::map<std::string,std::shared_ptr<receptor_i>> que2receptor_;  // 查询请求 id → receptor
                                std::map<std::string,std::shared_ptr<query_result_impt_t>> que2result_;  // 查询 id → 结果缓冲
                        };
        }
    }
}
#endif
