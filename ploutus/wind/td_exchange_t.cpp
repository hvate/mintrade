/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Jun Xie
 */
#include "td_exchange_t.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <sstream>
#include <string>
#include <cmath>
#include "fiddef.h"
#include "FixApi_mdb.h"
#include <iconv.h>
#include <stdlib.h>
#include <stdio.h>
#include <iostream>

using namespace ploutus::exchange::ftdc;
using namespace wind;
using namespace std;

namespace
{
//cancel struct
    struct wind_cancel_t
    {
        int commissonId;
        char tradePassWd[64];
        char userId[64];
    };

    struct order_reject_t
    {
    };

    struct wind_order_ex_t
    {
        char stockHolderId[64];
        char contractId[64];
        double price;
        long volume;
        int commissionType;
        int orderKind;
        char tradePassWd[64];
        char userId[64];
        char uId[17];
        int commissonId;
        int logicalId;
    };
}

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct order_traits<wind_order_ex_t>
            {
                template <typename login_t>
                static void from_login(
                    wind_order_ex_t & order,
                    const login_t &login)
                {
                    strcpy(order.userId,login.UserID);
                    strcpy(order.tradePassWd,login.Password);
                }
            };

            template<>
            struct order_traits<wind_cancel_t>
            {
                template <typename login_t>
                static void from_login(
                    wind_cancel_t & order,
                    const login_t &login)
                {
                    strcpy(order.userId,login.UserID);
                    strcpy(order.tradePassWd,login.Password);
                }
            };
        }
    }
}


namespace
{
    struct login_field_t
    {
        string addr;
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };

    struct loginrsp_field_t
    {
    };

    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    struct windOrderExecution
    {
        double price;
        long volume;
        long totalVolume;
        long totalCancelVolume;
        int commissionId;
        long commissionNum;
        string localId;
    };

    struct windOrderCxled
    {
        int commissionId;
        long totalVolume;
        long totalCancelVolume;
        long commissionNum;
        string localId;
    };

    struct trade_t
    {
        enum
        {
            EXE,
            CXL
        } type;
        union
        {
            windOrderExecution *exe;
            windOrderCxled *cxl;
        };
    };

    class td_spi_t;
    class td_api_t
    {
        public:
            td_api_t(const std::string & exchange)
            {
                Fix_Initialize();
                loginfo = make_shared<login_field_t>();
                exchange_ = exchange;
                conn = 0;
            }

            ~td_api_t()
            {
                if (conn)
                {
                    Fix_Close(conn);
                }
                Fix_Uninitialize();
            }

            void SubscribePrivateTopic(int tert)
            {
            }

            void SubscribePublicTopic(int tert)
            {
            }

            int ReqOrderInsert(wind_order_ex_t * pInsertOrderData, int);
            int ReqOrderAction(wind_cancel_t * pCancelOrderData, int);

            void Release()
            {
                delete this;
            }

            void Init();
            void RegisterSpi(td_spi_t *pSpi);
            void RegisterFront(char *pszFrontAddress)
            {
                string ip = pszFrontAddress;
                string port = "";
                if (ip.substr(0, 6) == "tcp://")
                {
                    ip = ip.substr(6);
                }
                auto pos = ip.find(':');
                if (pos != string::npos)
                {
                    port = ip.substr(pos + 1);
                }
                ip = ip.substr(0, pos);
                loginfo->addr = ip + "@" + port + "/tcp";
            }

            int ReqUserLogin(login_field_t *pReqUserLoginField, int);
            string get_uid(int cid)
            {
                unique_lock<mutex> lock(mutex_);
                auto it = cid2uid_.find(cid);
                if (it != cid2uid_.end())
                {
                    return (*it).second;
                }
                return "";
            }

            void set_uid(int cid, string uid)
            {
                unique_lock<mutex> lock(mutex_);
                cid2uid_[cid] = uid;
            }

            HANDLE_CONN get_conn()
            {
                return conn;
            }

            string get_exchange()
            {
                return exchange_;
            }

            shared_ptr<login_field_t> get_loginfo()
            {
                return loginfo;
            }

            td_spi_t* get_spi()
            {
                return spi_;
            }
 
        private:
            td_spi_t * spi_;
            shared_ptr<login_field_t> loginfo;
            HANDLE_CONN conn;
            string exchange_;
            mutex mutex_;
            map<int,string> cid2uid_;

            static bool connEvent(HANDLE_CONN conn, long nEvent, void *pRecv)
            {
                assert(nEvent==0);
                return true;
            }
    };

    class td_spi_t
    {
        public:
            virtual ~td_spi_t()
            {
            }
            virtual void OnRspOrderAction(
                    wind_cancel_t *pInputAction,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRspOrderInsert(
                    wind_order_ex_t *pInputAction,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnTrade(trade_t *pTrade) = 0;
            virtual void OnRtnOrder(order_reject_t *pOrder) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t *pRspUserLogin,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            bool OnRtnCommission(HANDLE_CONN conn, HANDLE_SESSION sess, long nSubs)
            {
                long wth=Fix_GetLong(sess,FID_WTH);
                string localId = api_->get_uid(wth);
                if (localId == "")
                {
                    logger_t::verbose("This commission {} is not below this td",wth);
                    return false;
                }
                char contractId[7];
                Fix_GetItem(sess,FID_ZQDM,contractId,7);
                long totalCancelVolume=Fix_GetLong(sess,FID_CDSL);
                long totalVolume=Fix_GetLong(sess,FID_ZCJSL);
                char cjje[19];
                Fix_GetItem(sess,FID_CJJG,cjje,19);
                char cjbh[17];
                char cxbz[2];
                Fix_GetItem(sess,FID_CXBZ,cxbz,2);
                Fix_GetItem(sess,FID_CJBH,cjbh,17);
                trade_t trade;
                windOrderExecution exe={};
                exe.price=Fix_GetDouble(sess,FID_CJJG);
                exe.volume=Fix_GetLong(sess,FID_CJSL);
                exe.totalCancelVolume=totalCancelVolume;
                exe.totalVolume=totalVolume;
                exe.commissionId=wth;
                exe.commissionNum=Fix_GetLong(sess,FID_WTSL);
                exe.localId=localId;
                trade.type = trade_t::EXE;
                trade.exe = &exe;
                logger_t::info("[WIND]CommissionTransaction calllback: Transaction number-> {} Cancel sign(TODO:W or O)-> {} "
                    "commission volume-> {} cancel volume-> {} transaction volume-> {} "
                    "this transaction volume-> {} this transaction price-> {} commissionId->{}",cjbh,cxbz,Fix_GetLong(sess,FID_WTSL),totalCancelVolume,
                    totalVolume,exe.volume,exe.price,wth);
                OnRtnTrade(&trade);
                return true;
            }

            bool OnRtnCommissionDeclare(HANDLE_CONN conn, HANDLE_SESSION sess, long nSubs)
            {
                long wth=Fix_GetLong(sess,FID_WTH);
                string localId = api_->get_uid(wth);
                if (localId == "")
                {
                    logger_t::verbose("This commission {} is not below this td",wth);
                    return false;
                }
                long qrbz=Fix_GetLong(sess,FID_QRBZ);
                char contractId[7];
                Fix_GetItem(sess,FID_ZQDM,contractId,7);
                long wtsl=Fix_GetLong(sess,FID_WTSL);
                long cdsl=Fix_GetLong(sess,FID_CDSL);
                long sbjg=Fix_GetLong(sess,FID_SBJG);
                char cxbz[2];
                char jgsm[65];
                char hzsj[9];
                Fix_GetItem(sess,FID_CXBZ,cxbz,2);
                Fix_GetItem(sess,FID_JGSM,jgsm,65);
                Fix_GetItem(sess,FID_HZSJ,hzsj,9);
                logger_t::info("[WIND]Commison Declare message callback:comfirm sign->{} wth->{} contractId->{} "
                    "cacel volume->{} declare reuslt-> {} "
                    "result instrument->{} comfirm time->{}",qrbz,wth,contractId,wtsl,cdsl,sbjg,cxbz,jgsm,hzsj);

                return true;
            }

            bool OnRtnCommissionCancel(HANDLE_CONN conn, HANDLE_SESSION sess, long nSubs)
            {
                long wth=Fix_GetLong(sess,FID_WTH);
                string localId = api_->get_uid(wth);
                if (localId == "")
                {
                    logger_t::verbose("This commission {} is not below this td",wth);
                    return false;
                }
                char contractId[7];
                Fix_GetItem(sess,FID_ZQDM,contractId,7);
                long wtsl=Fix_GetLong(sess,FID_WTSL);
                long cdsl=Fix_GetLong(sess,FID_CDSL);
                long cjsl=Fix_GetLong(sess,FID_CJSL);
                char cxbz[2];
                Fix_GetItem(sess,FID_CXBZ,cxbz,2);
                logger_t::info("[WIND]Commission cancel callback:contractId->{} commission volume {} "
                    "cancel(Real) volumn->{} transaction(Real) volumn->{} cancel sign->{} original commissionId->{}",contractId,wtsl,cdsl,cjsl,cxbz,wth);
                trade_t trade;
                windOrderCxled cxl={};
                cxl.commissionId=wth;
                cxl.totalCancelVolume=cdsl;
                cxl.totalVolume=cjsl;
                cxl.commissionNum=wtsl;
                cxl.localId=localId;
                trade.type = trade_t::CXL;
                trade.cxl = &cxl;
                OnRtnTrade(&trade);
                return true;
            }

            void setApi(td_api_t *api)
            {
                api_=api;
            }
           
        private:
            td_api_t * api_;

    };

    string code_convert(char *inbuf)
    {
        iconv_t cd=iconv_open("utf-8","gb2312");
        size_t srcLen=strlen(inbuf);
        size_t outLen =256;
        char utf_info[256];
        memset(utf_info, 0, outLen);
        char* srcStart = inbuf;
        char* tempOutBuffer = utf_info;
        iconv(cd,&srcStart, (size_t *)&srcLen, &tempOutBuffer, (size_t *)&outLen);
        iconv_close(cd);
        return string(utf_info);
    }

    void td_api_t::Init()
    {
        Fix_SetAppInfo("ZRXT01", "2.0");
        Fix_SetDefaultInfo("ZRXT01", "8", "9999", "1001"); 
        spi_->OnFrontConnected();
    }

    void td_api_t::RegisterSpi(td_spi_t *pSpi)
    {
        spi_ = pSpi;
        spi_->setApi(this);
    }

    int td_api_t::ReqOrderInsert(wind_order_ex_t * pInsertOrderData, int)
    {
        logger_t::info("[WIND_debug] orderDetail -3");
        char out[512];
        HANDLE_SESSION sess;
        char szPwd[64];
        memset(szPwd, 0, sizeof(szPwd));
        strcpy(szPwd,pInsertOrderData->tradePassWd);
        logger_t::info("[WIND_debug] orderDetail -2");
        Fix_Encode(szPwd);
        sess = Fix_AllocateSession( conn );
        logger_t::info("[WIND_debug] orderDetail -1");
        Fix_SetNode( sess, "172.30.3.92,0c:c4:7a:96:40:80");
        Fix_SetWTFS(sess,"32");
        logger_t::info("[WIND_debug] orderDetail 0");
        /*
        Fix_CreateReq( sess, 620002);//620001 represent contract buy or sell
        Fix_SetString( sess, FID_JYMM, szPwd );
        Fix_SetString( sess, FID_KHH, pInsertOrderData->userId );//userId==consumerId
        logger_t::info("[WIND_debug] orderDetail 0.1");
        int orderCount = 1;
        Fix_SetLong( sess, FID_COUNT, orderCount);
        logger_t::info("[WIND_debug] orderDetail 1");
        char orderDetail[30];
        char* pt = orderDetail;
        memset(orderDetail, 0, sizeof(orderDetail));
        strcpy(pt, exchange_.c_str());
        logger_t::info("[WIND_debug] orderDetail 2");
        pt += 2;
        strcpy(pt, pInsertOrderData->contractId);
        logger_t::info("[WIND_debug] orderDetail 3 {}.", std::string(orderDetail));
        // good
        pt += 6;
        logger_t::info("[WIND_debug] orderDetail 3.1 ***{}***.", std::string(orderDetail));
        // good
        logger_t::info("[WIND_debug] orderDetail 3.2 ***{}***.", std::string(orderDetail));
        // good
        logger_t::info("[WIND_debug] orderDetail 3.25 ***{}***.", std::string(to_string(pInsertOrderData->commissionType)));
        // good
        std::stringstream wtlb_ss;
        std::string wtlb_str;
        wtlb_ss << pInsertOrderData->commissionType;
        logger_t::info("[WIND_debug] orderDetail 3.3 ***{}***.", std::string(orderDetail));
        // good
        //strcpy(wtlb, wtlb_ss.str().c_str());
        strcpy(pt, wtlb_ss.str().c_str());
        logger_t::info("[WIND_debug] orderDetail 3.4 ***{}***.", std::string(orderDetail));
        // good
        // strcpy(pt, wtlb);
        logger_t::info("[WIND_debug] orderDetail 4 .");
        logger_t::info("[WIND_debug] orderDetail 4 {}.", std::string(orderDetail));
        pt += 1;
        //char wtjg[9];
        //sprintf(wtjg, "%f", pInsertOrderData->price);
        //strcpy(pt, wtjg);
        std::stringstream wtjg_ss;
        wtjg_ss << printf("%9.3f", pInsertOrderData->price);
        strcpy(pt, wtjg_ss.str().c_str());
        logger_t::info("[WIND_debug] orderDetail 5 {}.", std::string(orderDetail));
        pt += 9;
        std::stringstream wtsl_ss;
        wtsl_ss << printf("%9.3f", pInsertOrderData->volume);
        strcpy(pt, wtsl_ss.str().c_str());
        // char wtsl[9];
        // sprintf(wtsl, "%ld", pInsertOrderData->volume);
        // strcpy(pt, wtsl);
        logger_t::info("[WIND_debug] orderDetail 6 {}.", std::string(orderDetail));
        pt += 9;
        std::stringstream ddlx_ss;
        ddlx_ss << pInsertOrderData->orderKind;
        strcpy(pt, ddlx_ss.str().c_str());
        //char ddlx[3];
        //sprintf(ddlx, "%d", pInsertOrderData->orderKind);
        //strcpy(pt, ddlx);
        logger_t::info("[WIND_debug] orderDetail 7");
        Fix_SetString( sess, FID_FJXX, orderDetail);
        logger_t::info("[WIND_debug] orderDetail 8");
        logger_t::info("[WIND_debug] orderDetail {}.", std::string(orderDetail));
        */
        // MARK0
        Fix_CreateReq( sess, 620001);//620001 represent contract buy or sell
        Fix_SetString( sess, FID_KHH, pInsertOrderData->userId );//userId==consumerId
        Fix_SetString( sess, FID_GDH, pInsertOrderData->stockHolderId);
        Fix_SetString( sess, FID_JYS, exchange_.c_str());
        Fix_SetString( sess, FID_ZQDM, pInsertOrderData->contractId);
        Fix_SetDouble( sess, FID_WTJG, pInsertOrderData->price);
        Fix_SetLong( sess, FID_WTSL, pInsertOrderData->volume);
        Fix_SetLong( sess, FID_WTLB, pInsertOrderData->commissionType);
        Fix_SetLong( sess, FID_DDLX, pInsertOrderData->orderKind);
        Fix_SetString( sess, FID_JYMM, szPwd );
        logger_t::info("[WIND_debug] GDH {} JYMM {} JYS {} KHH {} WTJG {} "
                       "WTLB {} WTSL {} ZQDM {} DDLX {} ",
                       pInsertOrderData->stockHolderId, szPwd, exchange_.c_str(),
                       pInsertOrderData->userId, pInsertOrderData->price,
                       pInsertOrderData->commissionType, pInsertOrderData->volume,
                       pInsertOrderData->contractId, pInsertOrderData->orderKind);
        logger_t::verbose("[WIND]Start to order: contractId, commission price, commission volume, "
            ": {} {} {}",pInsertOrderData->contractId,pInsertOrderData->price,
            pInsertOrderData->volume);
        // Mark1
        if(Fix_Run(sess))
        {
            logger_t::verbose("[WIND]ReqOrderInsert back");
            int commissionId=Fix_GetLong(sess,FID_WTH);
            char message[1024];
            Fix_GetItem(sess,FID_MESSAGE,message,1023);
            Fix_GetErrMsg( sess, out, sizeof(out) );
            long nRetCode=Fix_GetCode(sess);
            long code=Fix_GetLong(sess,FID_CODE);
            if (commissionId!=0 && nRetCode>0 && code>0)
            {
                logger_t::info("[WIND]ReqOrderInsert Succeed: commissionId {} nRetCode{} uId{}",commissionId,nRetCode,pInsertOrderData->uId);
                pInsertOrderData->commissonId=commissionId;
                set_uid(commissionId, pInsertOrderData->uId);
                rsp_info_t rsp{0, ""};
                spi_->OnRspOrderInsert(pInsertOrderData, &rsp, 0, true);
            }
            else
            {
                pInsertOrderData->commissonId=0;
                string ret=code_convert(out);
                logger_t::info("[WIND]ReqOrderInsert failed {} nRetCode{}, uId {}",ret,nRetCode,pInsertOrderData->uId);
                rsp_info_t rsp{-1, ""};
                spi_->OnRspOrderInsert(pInsertOrderData, &rsp, 0, true);
            }
        }
        else
        {
            long nRetCode=Fix_GetCode(sess);
            pInsertOrderData->commissonId=0;
            Fix_GetErrMsg( sess, out, sizeof(out) );
            string ret=code_convert(out);
            logger_t::info("[WIND] ReqOrderInsert run failed: {} nRetCode {} uId {}",ret,nRetCode,pInsertOrderData->uId);
            rsp_info_t rsp{-1, ""};
            spi_->OnRspOrderInsert(pInsertOrderData, &rsp, 0, true);
        }
        Fix_ReleaseSession(sess);
        return 0;
    }

    int td_api_t::ReqOrderAction(wind_cancel_t * pCancelOrderData, int)
    {
        HANDLE_SESSION sess;
        char szPwd[64];
        memset(szPwd, 0, sizeof(szPwd));
        strcpy(szPwd,pCancelOrderData->tradePassWd);
        Fix_Encode(szPwd);
        sess = Fix_AllocateSession( conn );
        Fix_SetNode( sess, "172.30.3.92,0c:c4:7a:96:40:80");
        Fix_SetWTFS(sess,"32");
        Fix_CreateReq( sess, 620021);
        Fix_SetString( sess, FID_KHH, pCancelOrderData->userId);
        Fix_SetString( sess, FID_JYMM, szPwd);
        Fix_SetLong( sess, FID_WTH, pCancelOrderData->commissonId);
        logger_t::verbose("[WIND]Start to cancel order: commissonId {}",pCancelOrderData->commissonId);
        char message[256];
        if(Fix_Run(sess))
        {
            long cancelCommissionId=Fix_GetLong(sess,FID_WTH);
            long code=Fix_GetLong(sess,FID_CODE);
            if (cancelCommissionId!=0 && code>0)
            {
                logger_t::info("[WIND]ReqOrderAction Succeed: cancelCommissionId {}",cancelCommissionId);
            }
            else
            {
                Fix_GetItem(sess,FID_MESSAGE,message,256);
                string ret=code_convert(message);
                logger_t::info("[WIND]ReqOrderAction failed {}",ret);
                rsp_info_t rsp{-1, ""};
                spi_->OnRspOrderAction(nullptr, &rsp, 0, true);
            }
        }
        else
        {
            Fix_GetErrMsg( sess, message, 256 );
            string ret=code_convert(message);
            logger_t::info("[WIND] ReqOrderAction failed: {} ",ret);
            rsp_info_t rsp{-1, ""};
            spi_->OnRspOrderAction(nullptr, &rsp, 0, true);
        }
        Fix_ReleaseSession(sess);
        return 0;
    }

    int td_api_t::ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
    {
        strcpy(loginfo->UserID,pReqUserLoginField->UserID);
        strcpy(loginfo->Password,pReqUserLoginField->Password);
        logger_t::verbose("[WIND] TD login action started");
        conn = Fix_ConnectEx(loginfo->addr.c_str(), loginfo->UserID,loginfo->Password, "", "", "", "", false, 30);
        if(conn>0)
        {
            logger_t::verbose("[WIND] TD conn succeed");
            /* TODO
            auto *conn_func = +[](HANDLE_CONN conn, long nEvent, void *pRecv)->bool
            {
                assert(nEvent==0);
                return true;
            };
            Fix_SetConnEvent(conn, (void *)conn_func);
            */
            auto *commit_func = +[](HANDLE_CONN conn, HANDLE_SESSION sess, long nSubs,void *pData)->bool
            {
                return static_cast<td_spi_t*>(pData)->OnRtnCommission(conn,sess,nSubs);
            };
            long lSubscibe = Fix_MDBSubscibeByCustomer(
                    conn, 100064, (void *)commit_func, (void *)spi_, loginfo->UserID, loginfo->Password);
            if(lSubscibe<=0)
            {
                logger_t::erro("[WIND] Commission order message callback register failed");
            }
            else {
                logger_t::info("[WIND] Commission order message callback register succeed");
            }

            auto *declare_func = +[](HANDLE_CONN conn, HANDLE_SESSION sess, long nSubs,void *pData)->bool
            {
                return static_cast<td_spi_t*>(pData)->OnRtnCommissionDeclare(conn,sess,nSubs);
            };
            lSubscibe = Fix_MDBSubscibeByCustomer(
                    conn, 100065, (void *)declare_func, (void *)spi_, loginfo->UserID, loginfo->Password);
            if(lSubscibe<=0)
            {
                logger_t::erro("[WIND] Commion declare message callback register failed");
            }
            else {
                logger_t::info("[WIND] Commion declare message callback register succeed");
            }

            auto *cancel_func = +[](HANDLE_CONN conn, HANDLE_SESSION sess, long nSubs,void *pData)->bool
            {
                return static_cast<td_spi_t*>(pData)->OnRtnCommissionCancel(conn,sess,nSubs);
            };
            lSubscibe = Fix_MDBSubscibeByCustomer(
                    conn, 100066, (void *)cancel_func, (void *)spi_, loginfo->UserID, loginfo->Password);
            if(lSubscibe<=0)
            {
                logger_t::erro("[WIND] Commison cancel message callback register failed");
            }
            else {
                logger_t::info("[WIND] Commison cancel message callback register succeed");
            }
        }
        else
        {
            logger_t::info("[WIND] TD login failed");
        }
        rsp_info_t rsp { conn > 0 ? 0 : -1, "" };
        loginrsp_field_t loginrsp{};
        logger_t::verbose("[WIND] TD login action done");
        spi_->OnRspUserLogin(&loginrsp, &rsp, 0, true);
        return 0;
    }

    typedef td_exchange_imp_t<
        td_api_t,
        td_spi_t,
        login_field_t,
        loginrsp_field_t,
        wind_order_ex_t,
        wind_cancel_t,
        order_reject_t,
        trade_t,
        rsp_info_t> _imp_t;
    }

    class td_exchange_t::exchange_imp_t : private _imp_t
    {
        public:
            exchange_imp_t(
                const string & ip,
                const string & broker,
                const string & user,
                const string & password,
                const string & exchange,
                const string & stockAccount)
                :_imp_t(
                    ip,
                    broker,
                    user,
                    password,
                    int(0),
                    [exchange]()
                    {
                        return new td_api_t(exchange);
                    },
                    false),
                    stockAccount_(stockAccount)
            {
            }
            using _imp_t::send;
            using _imp_t::run;

        private:
            virtual string do_query_action(
                    query_order_t & query,
                    td_api_t *api) override final
            {
                if(query.kind() == query_order_t::POSITION)
                {
                    position_data.reset(new query_position_t);
                    if (api->get_conn() == 0)
                    {
                        return "";
                    }
                    HANDLE_SESSION sess;
                    char szPwd[64];
                    memset(szPwd, 0, sizeof(szPwd));
                    strcpy(szPwd, api->get_loginfo()->Password);
                    Fix_Encode(szPwd);
                    sess = Fix_AllocateSession(api->get_conn());
                    Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                    Fix_SetWTFS(sess,"32");
                    Fix_CreateReq(sess, 630004);//630004 investor position query
                    Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                    Fix_SetString(sess, FID_JYMM, szPwd);
                    logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                           api->get_loginfo()->UserID, api->get_loginfo()->Password);
                    if(Fix_Run(sess))
                    {
                        logger_t::info("[WIND_debug] position query started");
                        for (int i = 0; i < Fix_GetCount(sess); ++i)
                        {
                            auto bid = position_data->add_info();
                            char char_buf[512];
                            Fix_GetItem(sess, FID_ZQDM, char_buf, sizeof(char_buf), i);
                            string contractID(char_buf);
                            bid->set_contract(contractID);
                            long ydposition = Fix_GetLong(sess, FID_KMCSL, i); // 可卖出数量
                            bid->set_ydposition(ydposition);
                            double positioncost = Fix_GetDouble(sess, FID_CCJJ, i); // 持仓均价
                            bid->set_positioncost(positioncost);
                            double opencost = Fix_GetDouble(sess, FID_MRJJ, i); // 买入均价
                            bid->set_opencost(opencost);
                            long todayposition = Fix_GetLong(sess, FID_JCCL, i);
                            bid->set_todayposition(todayposition);

                            logger_t::info("[WIND_debug] contract {} ydposition {} "
                                    "positioncost {} opencost {} todayposition {}",
                                    contractID, ydposition, positioncost, opencost, todayposition);

                        }
                        logger_t::info("[WIND_debug] position query finished");
                    }
                    shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                    q->type = query_result_impt_t::POSITION;
                    q->position = position_data;
                    q->id = "WINDPOSITION";
                    // OnRtnQueryResult(q);
                    return "WINDPOSITION";
                }
                else if(query.kind() == query_order_t::PLACEORDER)
                {
                    placeorder_data.reset(new query_placeorder_t);
                    if (api->get_conn() == 0)
                    {
                        return "";
                    }
                    HANDLE_SESSION sess;
                    char szPwd[64];
                    memset(szPwd, 0, sizeof(szPwd));
                    strcpy(szPwd, api->get_loginfo()->Password);
                    Fix_Encode(szPwd);
                    sess = Fix_AllocateSession(api->get_conn());
                    Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                    Fix_SetWTFS(sess,"32");
                    //630005 investor order placement today
                    Fix_CreateReq(sess, 630005);
                    Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                    Fix_SetString(sess, FID_JYMM, szPwd);
                    logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                           api->get_loginfo()->UserID, api->get_loginfo()->Password);
                    if(Fix_Run(sess))
                    {
                        int result_count = Fix_GetCount(sess);
                        logger_t::info("[WIND_debug] order placement query started with {} results as follows:", result_count);
                        for (int i = 0; i < result_count; ++i)
                        {
                            auto result = placeorder_data->add_info();
                            char char_buf[512];
                            Fix_GetItem(sess, FID_ZQDM, char_buf, sizeof(char_buf), i);
                            string contractID(char_buf);
                            result->set_contract(contractID);
                            long orderNum = Fix_GetLong(sess, FID_WTSL, i); // 委托数量
                            //result->set_ordernum(orderNum);
                            double orderCost = Fix_GetDouble(sess, FID_WTJG, i); // 委托价格
                            //result->set_ordercost(orderCost);
                            long dealNum = Fix_GetLong(sess, FID_CJSL, i); // 成交数量
                            result->set_filled_volume(dealNum);
                            double dealCost = Fix_GetDouble(sess, FID_CJJG, i); // 成交价格
                            //result->set_dealcost(dealCost);

                            logger_t::info("[WIND_debug] contract {} orderNum {} "
                                    "orderCost {} dealNum {} dealCost {}",
                                    contractID, orderNum, orderCost, dealNum, dealCost);
                        }
                        logger_t::info("[WIND_debug] order placement query finished");
                    }
                    return "WINDPLACEORDER";
                }
                else if(query.kind() == query_order_t::CUSTOMERCAPITAL)
                {
                    customercapital_data.reset(new query_customercapital_t);
                    if (api->get_conn() == 0)
                    {
                        return "";
                    }
                    HANDLE_SESSION sess;
                    char szPwd[64];
                    memset(szPwd, 0, sizeof(szPwd));
                    strcpy(szPwd, api->get_loginfo()->Password);
                    Fix_Encode(szPwd);
                    sess = Fix_AllocateSession(api->get_conn());
                    Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                    Fix_SetWTFS(sess,"32");
                    //630002 customer capital information 
                    Fix_CreateReq(sess, 630002);
                    Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                    Fix_SetString(sess, FID_JYMM, szPwd);
                    logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                           api->get_loginfo()->UserID, api->get_loginfo()->Password);
                    if(Fix_Run(sess))
                    {
                        int result_count = Fix_GetCount(sess);
                        logger_t::info("[WIND_debug] customer capital info query started with {} results as follows:", result_count);
                        for (int i = 0; i < result_count; ++i)
                        {
                            auto bid = customercapital_data->add_info();
                            double availCap = Fix_GetDouble(sess, FID_KYZJ, i); // 可用资金
                            bid->set_availablecapital(availCap);
                            double frozonCap = Fix_GetDouble(sess, FID_DJJE, i); // 冻结金额
                            bid->set_frozoncapital(frozonCap);
                            double mktval = Fix_GetDouble(sess, FID_ZQSZ, i); // 证券市值
                            bid->set_marketvalue(mktval);
                            logger_t::info("[WIND_debug] "
                                    "availableCapital {} frozonCapital {} marketValue {}",
                                    availCap, frozonCap, mktval);

                        }
                        logger_t::info("[WIND_debug] customer capital query finished");
                    }
                    return "WINDCUSTOMERCAPITAL";
                }
                else
                {
                    return "";
                }
            } 

            virtual void do_query_action_with_id(
                    query_order_t & query,
                    td_api_t *api, 
                    int query_id) override final
            {
                logger_t::verbose("[WIND_debug] query_id = {} ", query_id);
                if(query.kind() == query_order_t::POSITION)
                {
                    position_data.reset(new query_position_t);
                    if (api->get_conn() == 0)
                    {
                        return;
                    }
                    HANDLE_SESSION sess;
                    char szPwd[64];
                    memset(szPwd, 0, sizeof(szPwd));
                    strcpy(szPwd, api->get_loginfo()->Password);
                    Fix_Encode(szPwd);
                    sess = Fix_AllocateSession(api->get_conn());
                    Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                    Fix_SetWTFS(sess,"32");
                    Fix_CreateReq(sess, 630004);//630004 investor position query
                    Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                    Fix_SetString(sess, FID_JYMM, szPwd);
                    logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                           api->get_loginfo()->UserID, api->get_loginfo()->Password);
                    if(Fix_Run(sess))
                    {
                        logger_t::verbose("[WIND_debug] position query started");
                        for (int i = 0; i < Fix_GetCount(sess); ++i)
                        {
                            auto bid = position_data->add_info();
                            char char_buf[512];
                            Fix_GetItem(sess, FID_ZQDM, char_buf, sizeof(char_buf), i);
                            string contractID(char_buf);
                            bid->set_contract(contractID);
                            long ydposition = Fix_GetLong(sess, FID_KMCSL, i); // 可卖出数量
                            bid->set_ydposition(ydposition);
                            double positioncost = Fix_GetDouble(sess, FID_CCJJ, i); // 持仓均价
                            bid->set_positioncost(positioncost);
                            double opencost = Fix_GetDouble(sess, FID_MRJJ, i); // 买入均价
                            bid->set_opencost(opencost);
                            long todayposition = Fix_GetLong(sess, FID_JCCL, i);
                            bid->set_todayposition(todayposition);

                            logger_t::info("[WIND_debug] contract {} ydposition {} "
                                    "positioncost {} opencost {} todayposition {}",
                                    contractID, ydposition, positioncost, opencost, todayposition);

                        }
                        logger_t::verbose("[WIND_debug] position query finished");
                    }
                    shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                    q->type = query_result_impt_t::POSITION;
                    q->position = position_data;
                    q->id = to_string(query_id);
                    OnRtnQueryResult(q);
                }
                else if(query.kind() == query_order_t::PLACEORDER)
                {
                    placeorder_data.reset(new query_placeorder_t);
                    if (api->get_conn() == 0)
                    {
                        return;
                    }
                    HANDLE_SESSION sess;
                    char szPwd[64];
                    memset(szPwd, 0, sizeof(szPwd));
                    strcpy(szPwd, api->get_loginfo()->Password);
                    Fix_Encode(szPwd);
                    sess = Fix_AllocateSession(api->get_conn());
                    Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                    Fix_SetWTFS(sess,"32");
                    //630005 investor order placement today
                    Fix_CreateReq(sess, 630005);
                    Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                    Fix_SetString(sess, FID_JYMM, szPwd);
                    logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                           api->get_loginfo()->UserID, api->get_loginfo()->Password);
                    if(Fix_Run(sess))
                    {
                        int result_count = Fix_GetCount(sess);
                        logger_t::info("[WIND_debug] order placement query started with {} results as follows:", result_count);
                        for (int i = 0; i < result_count; ++i)
                        {
                            auto result = placeorder_data->add_info();
                            char char_buf[512];
                            Fix_GetItem(sess, FID_ZQDM, char_buf, sizeof(char_buf), i);
                            string contractID(char_buf);
                            result->set_contract(contractID);
                            long exchange_id = Fix_GetLong(sess,FID_WTH, i);
                            result->set_exchange_id(to_string(exchange_id));
                            long orderNum = Fix_GetLong(sess, FID_WTSL, i); // 委托数量
                            result->set_target_vo(orderNum);
                            double orderCost = Fix_GetDouble(sess, FID_WTJG, i); // 委托价格
                            result->set_target_px(orderCost);
                            long dealNum = Fix_GetLong(sess, FID_CJSL, i); // 成交数量
                            result->set_filled_volume(dealNum);
                            long cancelNum = Fix_GetLong(sess, FID_CDSL, i); // 撤单数量
                            result->set_cancel_volume(cancelNum);
                            long remainNum = orderNum - dealNum - cancelNum;
                            result->set_remain_volume(remainNum);
                            double dealCost = Fix_GetDouble(sess, FID_CJJG, i); // 成交价格
                            result->set_avg_filled_px(dealCost);
                            auto orderStatus = Fix_GetLong(sess, FID_SBJG, i);
                            if (orderStatus != 6 && orderStatus != 7 && orderStatus != 8) {
                                result->set_done(false);
                            }
                            else {
                                result->set_done(true);
                            }
                            logger_t::info("[WIND_debug] contract {} orderNum {} "
                                    "orderCost {} dealNum {} dealCost {}",
                                    contractID, orderNum, orderCost, dealNum, dealCost);

                        }
                        logger_t::verbose("[WIND_debug] order placement query finished");
                    }
                    shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                    q->type = query_result_impt_t::PLACEORDER;
                    q->placeorder = placeorder_data;
                    q->id = to_string(query_id);
                    OnRtnQueryResult(q);
                }
                else if(query.kind() == query_order_t::CUSTOMERCAPITAL)
                {
                    customercapital_data.reset(new query_customercapital_t);
                    if (api->get_conn() == 0)
                    {
                        return;
                    }
                    HANDLE_SESSION sess;
                    char szPwd[64];
                    memset(szPwd, 0, sizeof(szPwd));
                    strcpy(szPwd, api->get_loginfo()->Password);
                    Fix_Encode(szPwd);
                    sess = Fix_AllocateSession(api->get_conn());
                    Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                    Fix_SetWTFS(sess,"32");
                    //630002 customer capital information 
                    Fix_CreateReq(sess, 630002);
                    Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                    Fix_SetString(sess, FID_JYMM, szPwd);
                    logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                           api->get_loginfo()->UserID, api->get_loginfo()->Password);
                    if(Fix_Run(sess))
                    {
                        int result_count = Fix_GetCount(sess);
                        logger_t::info("[WIND_debug] customer capital info query started with {} results as follows:", result_count);
                        for (int i = 0; i < result_count; ++i)
                        {
                            auto bid = customercapital_data->add_info();
                            double availCap = Fix_GetDouble(sess, FID_KYZJ, i); // 可用资金
                            bid->set_availablecapital(availCap);
                            double frozonCap = Fix_GetDouble(sess, FID_DJJE, i); // 冻结金额
                            bid->set_frozoncapital(frozonCap);
                            double mktval = Fix_GetDouble(sess, FID_ZQSZ, i); // 证券市值
                            bid->set_marketvalue(mktval);
                            logger_t::info("[WIND_debug] "
                                    "availableCapital {} frozonCapital {} marketValue {}",
                                    availCap, frozonCap, mktval);
                            char account[512];
                            Fix_GetItem(sess, FID_ZJZH, account, sizeof(account), i);
                            logger_t::info("[WIND_debug] account {}", string(account));
                        }
                        logger_t::verbose("[WIND_debug] customer capital query finished");
                    }
                    shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                    q->type = query_result_impt_t::CUSTOMERCAPITAL;
                    q->customercapital = customercapital_data;
                    q->id = to_string(query_id);
                    OnRtnQueryResult(q);
                }
                else
                {
                    return;
                }
            } 

            virtual void do_money_trans_action(
                        money_transfer_t & money_trans_order,
                        td_api_t *api) override final
            {
                logger_t::info("[WIND_debug] currency_kind = {} ", money_trans_order.currency());
                logger_t::info("[WIND_debug] account = {} ", money_trans_order.account());
                logger_t::info("[WIND_debug] amount = {} ", money_trans_order.amount());
                if (money_trans_order.is_trans_in()) {
                    logger_t::info("[WIND_debug] transfer IN");
                }
                else {
                    logger_t::info("[WIND_debug] transfer OUT");
                }
                if (api->get_conn() == 0)
                {
                    return;
                }
                HANDLE_SESSION sess;
                char szPwd[64];
                memset(szPwd, 0, sizeof(szPwd));
                strcpy(szPwd, api->get_loginfo()->Password);
                Fix_Encode(szPwd);
                sess = Fix_AllocateSession(api->get_conn());
                Fix_SetNode(sess, "172.30.3.92,0c:c4:7a:96:40:80");
                Fix_SetWTFS(sess,"32");
                if (money_trans_order.is_trans_in()) {
                    Fix_CreateReq(sess, 610403);//610403 money IN
                }
                else {
                    Fix_CreateReq(sess, 610404);//610404 money OUT
                }
                Fix_SetString(sess, FID_KHH, api->get_loginfo()->UserID);
                Fix_SetString(sess, FID_JYMM, szPwd);
                Fix_SetString(sess, FID_BZ, money_trans_order.currency().c_str());
                Fix_SetString(sess, FID_ZJZH, money_trans_order.account().c_str());
                Fix_SetDouble(sess, FID_FSJE, money_trans_order.amount());
                logger_t::info("[WIND_debug] KHH {} JYMM {} ",
                       api->get_loginfo()->UserID, api->get_loginfo()->Password);
                logger_t::info("[WIND_debug] money transfer started");
                if(Fix_Run(sess))
                {
                    int rslt_code = Fix_GetLong(sess, FID_CODE);
                    char message_buf[512];
                    Fix_GetItem(sess, FID_MESSAGE, message_buf, sizeof(message_buf));
                    logger_t::info("[WIND_debug] code {} message {}", rslt_code, string(message_buf));

                    int serial_num = Fix_GetLong(sess, FID_LSH);
                    double accountCapital = Fix_GetDouble(sess, FID_ZHYE); // 账户余额
                    double availableCapital= Fix_GetDouble(sess, FID_KYZJ); // 可用资金
                    double tPlus2Capital= Fix_GetDouble(sess, FID_T2KYZJ); // T+2可用资金
                    logger_t::info("[WIND_debug] serial_num {} accountCapital {} "
                                    "availableCapital {} tPlus2Capital {}",
                                    serial_num, accountCapital, availableCapital, tPlus2Capital);
                }
                logger_t::info("[WIND_debug] money transfer finished");
            }

            virtual void do_batch_place_order_action(
                        std::vector<shared_ptr<wind_order_ex_t>> order_list,
                        td_api_t *api) override final
            {
                if (order_list.empty()) 
                {
                    logger_t::info("[WIND_debug] orderDetail -100, order list empty");
                    return;
                }

                auto first_order = order_list[0];
                logger_t::info("[WIND_debug] orderDetail -3");
                char out[512];
                HANDLE_SESSION sess;
                char szPwd[64];
                memset(szPwd, 0, sizeof(szPwd));
                strcpy(szPwd,first_order->tradePassWd);
                logger_t::info("[WIND_debug] orderDetail -2");
                Fix_Encode(szPwd);
                sess = Fix_AllocateSession( api->get_conn() );
                logger_t::info("[WIND_debug] orderDetail -1");
                Fix_SetNode( sess, "172.30.3.92,0c:c4:7a:96:40:80");
                // TODO
                Fix_SetWTFS(sess,"8");
                //Fix_SetWTFS(sess,"32");
                logger_t::info("[WIND_debug] orderDetail 0");
                Fix_CreateReq( sess, 620002);//620001 represent contract buy or sell
                Fix_SetString( sess, FID_JYMM, szPwd );
                Fix_SetString( sess, FID_KHH, first_order->userId );//userId==consumerId
                unsigned int order_list_size = order_list.size();
                logger_t::info("[WIND_debug] orderDetail 0.1, list size = {}", order_list_size);
                Fix_SetLong( sess, FID_COUNT, order_list_size);
                logger_t::info("[WIND_debug] orderDetail 1");
                char orderDetail[15000];
                char* pt = orderDetail;
                memset(orderDetail, 0, sizeof(orderDetail));
                std::string logicalIdList;

                for (unsigned int i = 0; i < order_list_size; ++i) 
                {
                    auto order = order_list[i];
                    logicalIdList += std::to_string(order->logicalId);
                    if (i < order_list_size - 1) 
                    {
                        logicalIdList += ',';
                    }
                    // TODO mark
                    strcpy(pt, api->get_exchange().c_str());
                    logger_t::info("[WIND_debug] orderDetail 2");
                    pt += 2;
                    strcpy(pt, order->contractId);
                    logger_t::info("[WIND_debug] orderDetail 3 {}.", std::string(orderDetail));
                    // good
                    pt += 6;
                    logger_t::info("[WIND_debug] orderDetail 3.1 ***{}***.", std::string(orderDetail));
                    std::stringstream wtlb_ss;
                    std::string wtlb_str;
                    wtlb_ss << order->commissionType;
                    logger_t::info("[WIND_debug] orderDetail 3.3 ***{}***.", std::string(orderDetail));
                    strcpy(pt, wtlb_ss.str().c_str());
                    logger_t::info("[WIND_debug] orderDetail 3.4 ***{}***.", std::string(orderDetail));
                    // good
                    // strcpy(pt, wtlb);
                    logger_t::info("[WIND_debug] orderDetail 4 .");
                    logger_t::info("[WIND_debug] orderDetail 4 {}.", std::string(orderDetail));
                    pt += 1;
                    //std::stringstream wtjg_ss;
                    //wtjg_ss << printf("%9.3f", order->price);
                    //logger_t::info("[WIND_debug] orderDetail 4.5 ***{}***.", wtjg_ss.str());
                    //strcpy(pt, wtjg_ss.str().c_str());
                    sprintf(pt, "%9.3f", order->price);
                    pt += 9;
                    logger_t::info("[WIND_debug] orderDetail 5 {}.", std::string(orderDetail));
                    //std::stringstream wtsl_ss;
                    //wtsl_ss << printf("%9.3f", order->volume);
                    //logger_t::info("[WIND_debug] orderDetail 5.5 ***{}***.", wtsl_ss.str());
                    //strcpy(pt, wtsl_ss.str().c_str());
                    sprintf(pt, "%9ld", order->volume);
                    pt += 9;
                    logger_t::info("[WIND_debug] orderDetail 6 {}.", std::string(orderDetail));
                    //std::stringstream ddlx_ss;
                    //ddlx_ss << order->orderKind;
                    //strcpy(pt, ddlx_ss.str().c_str());
                    sprintf(pt, "%3d", order->orderKind);
                    pt += 3;
                    logger_t::info("[WIND_debug] orderDetail 7 {}.", std::string(orderDetail));

                    logger_t::verbose("[WIND]Start to order: contractId, commission price, commission volume, "
                        ": {} {} {}",order->contractId,order->price,
                        order->volume);
                } // for (int i = 0; ...

                Fix_SetString( sess, FID_FJXX, orderDetail);
                logger_t::verbose("[WIND_debug] logicalIdList {}.", logicalIdList);
                Fix_SetString( sess, FID_WTPCH, logicalIdList.c_str());
                if(Fix_Run(sess))
                {
                    std::cout << "[WIND_DEBUG] 620002 Fix_Run session succeed" << std::endl;
                    int rslt_code = Fix_GetLong(sess, FID_CODE);
                    long nRetCode=Fix_GetCode(sess);
                    char message_buf[255];
                    Fix_GetItem(sess, FID_MESSAGE, message_buf, sizeof(message_buf));
                    logger_t::info("[WIND_debug] code {} message {}", rslt_code, string(message_buf));
                    std::cout << "[WIND_debug] " << rslt_code << " " << string(message_buf) << std::endl;
                    char commissionId_char[1000];
                    Fix_GetItem(sess, FID_EN_WTH, commissionId_char, sizeof(commissionId_char));
                    std::cout << "[WIND_DEGUG] commissionID_char = " << commissionId_char << std::endl;
                    char logicalId_char[1000];
                    Fix_GetItem(sess, FID_WTPCH, logicalId_char, sizeof(logicalId_char));
                    std::cout << "[WIND_DEGUG] logicalId_char = " << logicalId_char << std::endl;
                    Fix_GetErrMsg( sess, out, sizeof(out) );
                    int commissionCount = Fix_GetLong(sess, FID_MEMCOUNT); // 总笔数
                    int succComissionCount= Fix_GetDouble(sess, FID_COUNT); // 成功笔数
                    int failCommissionCount = Fix_GetDouble(sess, FID_ROWCOUNT); // 失败笔数
                    logger_t::info("[WIND_debug] commissionID {} total commisison count {} success {} "
                                    "fail {}",
                                    commissionId_char, commissionCount, succComissionCount, failCommissionCount);
                    std::stringstream ss(commissionId_char);
                    std::string item;
                    std::vector<std::string> tokens;
                    std::stringstream logical_ss(logicalId_char);
                    std::string logical_item;
                    std::vector<std::string> logical_tokens;
                    char delim = ',';
                    while (std::getline(ss, item, delim)) 
                    {
                        tokens.push_back(std::move(item));
                    }

                    while (std::getline(logical_ss, logical_item, delim)) 
                    {
                        logical_tokens.push_back(std::move(logical_item));
                    }

                    assert(tokens.size() == order_list_size);
                    assert(logical_tokens.size() == order_list_size or logical_tokens.size() <= 1);
                    std::cout << "[WIND_DEGUG] logical tokens len = " << logical_tokens.size() << std::endl;
                    for (unsigned int i = 0; i < logical_tokens.size(); ++i) 
                    {
                        std::cout << logical_tokens[i] << std::endl;
                    }
                    std::cout << "[WIND_DEGUG] order_list_size = " << order_list_size << std::endl;

                    for (unsigned int i = 0; i < order_list_size; ++i) 
                    {
                        auto order = order_list[i];
                        int commissionId = std::stoi(tokens[i]);
                        int logical_id = -1;

                        if (logical_tokens.size() == order_list_size) 
                        {
                            std::cout << "[WIND_DEGUG] logical_id found!" << std::endl;
                            logical_id = std::stoi(logical_tokens[i]);
                        }

                        std::cout << "[WIND_DEGUG] logicalId = " << logical_id << std::endl;
                        std::cout << "[WIND_DEGUG] order logical id = " << order_list[i]->logicalId << std::endl;
                        assert(logical_id == order_list[i]->logicalId);
                        if (commissionId>0 && nRetCode>0 && rslt_code>0)
                        {
                            logger_t::info("[WIND]ReqOrderInsert Succeed: commissionId {} nRetCode{} uId{}",commissionId,nRetCode,order->uId);
                            order->commissonId=commissionId;
                            api->set_uid(commissionId, order->uId);
                            rsp_info_t rsp{0, ""};
                            api->get_spi()->OnRspOrderInsert(order.get(), &rsp, 0, true);
                        }
                        else
                        {
                            order->commissonId=0;
                            string ret=code_convert(out);
                            logger_t::info("[WIND]ReqOrderInsert failed {} nRetCode{}, uId {}",ret,nRetCode,order->uId);
                            rsp_info_t rsp{-1, ""};
                            api->get_spi()->OnRspOrderInsert(order.get(), &rsp, 0, true);
                        }
                    }
                } // if Fix_run(session...
                else 
                {
                    logger_t::info("[WIND] 620002 run session failed");
                }
                logger_t::info("[WIND_debug] batch place order finished");
                Fix_ReleaseSession(sess);
            }

            virtual void do_proto2td_action(
                const loginrsp_field_t & login,
                const cancel_order_t & from,
                wind_cancel_t &to) override final
            {
                to.commissonId = stoi(from.exchange_id());
            }

            virtual string do_proto2td_order(
                const place_order_t & from,
                wind_order_ex_t & to) override final
            {
                const int BUY = 1;
                const int SELL = 2;
                const int ETF_OFFSET = 28;
                to.commissionType = from.volume() > 0 ? BUY : SELL;
                if (from.operation_type() == place_order_t::ETF)
                {
                    to.commissionType += ETF_OFFSET;
                }
                const int LIMIT_ORDER = 0;
                to.orderKind = LIMIT_ORDER;
                strcpy(to.contractId, from.contract().c_str());
                to.price = from.price();
                to.volume = std::abs(from.volume());
                strcpy(to.stockHolderId, stockAccount_.c_str());

                if (from.has_logical_id()) 
                {
                    to.logicalId = from.logical_id();
                }
                else 
                {
                    to.logicalId = -1;
                }
                ostringstream oss;
                oss << std::hex << calendar_time_t::local_time().nano_since_epoch();
                strcpy(to.uId, oss.str().c_str());
                return oss.str();
            }

            virtual string do_get_exch_order_id(
                const order_reject_t & order) override final
            {
                return "";
            }
        
            virtual string do_get_td_place_id(
                const wind_order_ex_t & order) override final
            {
                return string(order.uId);
            }

            virtual string do_get_td_trade_id(
                const trade_t & trade) override final
            {
                return trade.type == trade_t::EXE
                    ? trade.exe->localId
                    : trade.cxl->localId;
            }

            virtual string do_get_td_order_id(
                const order_reject_t & order) override final
            {
                return "";
            }

            virtual bool do_td2proto_result(
                const wind_order_ex_t & order,
                const rsp_info_t & resp,
                order_result_t & result) override final
            {
                result.set_exchange_id(to_string(order.commissonId));
                /*
                if (resp.ErrorID!=0)
                {
                    result.set_cancel_volume(result.remain_volume());
                    result.set_remain_volume(0);
                }
                */
                return true;
            }

            virtual bool do_td2proto_result(
                const trade_t & trade,
                order_result_t & result) override final
            {
                if(result.done())
                {
                    return false;
                }
                int64_t cancel_volume=0;
                int64_t current = 0;
                int64_t fill_volume=0;
                int64_t commisson_volume=0;
                int64_t current_cancel_volume=0;
                if(trade.type==trade_t::EXE)
                {
                    result.set_status(order_result_t::PARTIAL);
                    current = result.remain_volume() > 0 ?(int64_t)trade.exe->volume:-1*(int64_t)trade.exe->volume;
                    cancel_volume=result.remain_volume() > 0 ?(int64_t)trade.exe->totalCancelVolume:-1*(int64_t)trade.exe->totalCancelVolume;
                    fill_volume=result.remain_volume() > 0 ?(int64_t)trade.exe->totalVolume:-1*(int64_t)trade.exe->totalVolume;
                    commisson_volume=result.remain_volume() > 0 ?(int64_t)trade.exe->commissionNum:-1*(int64_t)trade.exe->commissionNum;
                    current_cancel_volume=cancel_volume-result.cancel_volume();
                    result.set_price(trade.exe->price);
                    result.set_volume(current);
                    result.set_cancel(current_cancel_volume);
                    result.set_filled_volume(fill_volume);
                    result.set_cancel_volume(cancel_volume);
                }
                else
                {
                    commisson_volume=result.remain_volume() > 0 ?(int64_t)trade.cxl->commissionNum:-1*(int64_t)trade.cxl->commissionNum;
                    current =result.remain_volume() > 0 ? (int64_t)trade.cxl->totalVolume : -1 * (int64_t)trade.cxl->totalVolume;
                    cancel_volume=result.remain_volume() > 0 ?(int64_t)trade.cxl->totalCancelVolume:-1*(int64_t)trade.cxl->totalCancelVolume;
                    fill_volume=result.remain_volume() > 0 ?(int64_t)trade.cxl->totalVolume:-1*(int64_t)trade.cxl->totalVolume;
                    current_cancel_volume=cancel_volume-result.cancel_volume();
                    result.set_cancel(current_cancel_volume);
                    result.set_filled_volume(current);
                    result.set_cancel_volume(cancel_volume);
                    result.set_volume(0);
                    result.set_price(0);
                }
                result.set_remain_volume(commisson_volume-fill_volume-cancel_volume);
                if(result.remain_volume()!=0)
                {
                    return true;;
                }
                result.set_done(true);
                if (result.filled_volume() == 0)
                {
                    result.set_status(order_result_t::CANCEL);
                }
                else if (result.cancel_volume() == 0)
                {
                    result.set_status(order_result_t::FILLED);
                }
                else
                {
                    result.set_status(order_result_t::PARTIAL);
                }
                return true;
            }

            virtual bool do_td2proto_result(
                const order_reject_t & order,
                order_result_t & result) override final
            {
                result.set_status(order_result_t::REJECT);
                result.set_done(true);
                return true;
            }
    private:
        string stockAccount_;
        shared_ptr<query_position_t> position_data;  
        shared_ptr<query_placeorder_t> placeorder_data;  
        shared_ptr<query_customercapital_t> customercapital_data;  
    };

void td_exchange_t::send(msg_t & req, shared_ptr<receptor_i> receptor)
{
    return impl_->send(req, receptor);
}

td_exchange_t::td_exchange_t(
    const string & ip,
    const string & broker,
    const string & user,
    const string & password,
    const string & exchange,
    const string & stockAccount):
    impl_(new exchange_imp_t(ip, broker, user, password, exchange,stockAccount))
{
    impl_->run();
}

td_exchange_t::~td_exchange_t()
{

}


