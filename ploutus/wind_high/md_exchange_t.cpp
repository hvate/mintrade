/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Jun Xie
 */

#include "md_exchange_t.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/utils/closure_t.h>
#include <ploutus/log/logger_t.h>
#include <string>
#include <map>
#include <mutex>
#include "TDFAPI.h"
#include "TDFAPIStruct.h"

using namespace wind_high;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;
using ploutus::utils::closure_t;
using namespace std;

namespace
{
    static const double WIND_DIV=10000.0;
    struct WIND_MARKET_DATA
    {
        char InstrumentID[32];
        enum
        {
            INDEX_DATA,
            MARKET_DATA
        } type;
        union
        {
            TDF_MARKET_DATA md;
            TDF_INDEX_DATA id;
        };
    };
    template<typename WIND_MARKET_DATA>
    struct md_wind_traits 
    {
        static string to_date(const WIND_MARKET_DATA & data) 
        {
            if(data.type == WIND_MARKET_DATA::MARKET_DATA)
            {
                return to_string(data.md.nActionDay);
            }
            else
            {
                return to_string(data.id.nActionDay);
            }
        }
        static string convert_time(int nTime)
        {
            ostringstream oss;
            oss<<setw(9)<<setfill('0')<<nTime;
            auto time = oss.str();
            time.insert(6, ".");
            time.insert(4, ":");
            time.insert(2, ":");
            return time;
        }
        static string to_time(const WIND_MARKET_DATA & data)
        {
            if(data.type == WIND_MARKET_DATA::MARKET_DATA)
            {
                return convert_time(data.md.nTime);
            }
            else
            {
                return convert_time(data.id.nTime);
            }
        }
    };
    template<typename WIND_MARKET_DATA>
    struct md_wind_day_traits 
    {
        static string to_trade_day(const WIND_MARKET_DATA & data) 
        {
            if(data.type==WIND_MARKET_DATA::MARKET_DATA)
                return to_string(data.md.nTradingDay);
            else
                return to_string(data.id.nTradingDay);
        }
    };

    template<typename WIND_MARKET_DATA>
    struct to_wind_market_data_t{
        public:
            void operator()(market_data_t & to, const WIND_MARKET_DATA & from,
                uint64_t nano_since_epoch) 
            {
                to.clear_ask();
                to.clear_bid();
                to.mutable_timestamps()->set_exchange(
                    calendar_time_t(md_wind_traits<WIND_MARKET_DATA>::to_date(from),
                    md_wind_traits<WIND_MARKET_DATA>::to_time(from)).nano_since_epoch());
                to.mutable_timestamps()->set_dataserver(nano_since_epoch);
                to.set_tradingday(md_wind_day_traits<WIND_MARKET_DATA>::to_trade_day(from));
                switch (from.type)
                {
                    case WIND_MARKET_DATA::INDEX_DATA:
                        {
                            to.set_contract(string(from.id.szCode));
                            to.set_lastprice(double(from.id.nLastIndex)/WIND_DIV);
                            to.set_volume(from.id.iTotalVolume);
                            to.set_turnover(double(from.id.iTurnover));
                        }
                        break;
                    case WIND_MARKET_DATA::MARKET_DATA:
                        {
                            to.set_contract(string(from.md.szCode));
                            to.set_lastprice(double(from.md.nMatch)/WIND_DIV);
                            to.set_volume(from.md.iVolume);
                            to.set_turnover(double(from.md.iTurnover));
                            to.set_max_price(double(from.md.nHighLimited)/WIND_DIV);
                            to.set_min_price(double(from.md.nLowLimited)/WIND_DIV);
                            to.set_lastprice(double(from.md.nMatch)/WIND_DIV);
                            auto bid=to.add_bid();
                            int i = 0,j=0;
                            for (i = 0; i < 9; i++) 
                            {
                                bid->set_price(double(from.md.nBidPrice[i])/WIND_DIV);
                                bid->set_volume(from.md.nBidVol[i]);
                                bid=to.add_bid();
                            }
                            bid->set_price(double(from.md.nBidPrice[i])/WIND_DIV);
                            bid->set_volume(from.md.nBidVol[i]);
                            auto ask = to.add_ask();
                            for (j = 0; j < 9; j++) 
                            {
                                ask->set_price(double(from.md.nAskPrice[j])/WIND_DIV);
                                ask->set_volume(from.md.nAskVol[j]);
                                ask=to.add_ask();
                            }
                            ask->set_price(double(from.md.nAskPrice[j])/WIND_DIV);
                            ask->set_volume(from.md.nAskVol[j]);			
                        }
                        break;
                    default:
                        assert(false);
                        break;
                }
            }
    };

    struct login_field_t 
    {
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };

    struct loginrsp_field_t 
    {
    };

    struct instr_field_t 
    {
        char *InstrumentID;
    };

    struct rsp_info_t 
    {
        int ErrorID;
        char ErrorMsg[128];
    };
    class _spi_i 
    {
        public:
            virtual ~_spi_i(){}
            virtual void OnRspSubMarketData(instr_field_t *pSpecificInstrument,
                    rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(WIND_MARKET_DATA *pDepthMarketData)=0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(loginrsp_field_t *pRspUserLogin,
                    rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
        private:
            void DealTdfMarketData(TDF_MSG *pMsgHead, int nItems)
            {
                TDF_MARKET_DATA* pMarket=(TDF_MARKET_DATA*)pMsgHead->pData;
                for(int i=0;i<nItems;i++)
                {
                    TDF_MARKET_DATA marketData = pMarket[i];
                    int code = std::atoi(marketData.szCode);
                    if(checkIfExist(code,marketData.nTime,&quoteId2Stamp_))
                    {
                        continue;
                    }
                    WIND_MARKET_DATA windData;
                    windData.type=WIND_MARKET_DATA::MARKET_DATA;
                    windData.md=marketData;
                    logger_t::verbose( "Quote records:code:{},actionDay:{},time:{},lastPrice:{},volume:{}　turnOver:{} "
                        "maxPrice:{} minPrice:{} bidPrice/bidVol:{} {}　{} {}　{} {} {} {} {} {} askPrice/askVol:{} {}　{} {}　{} {} {} {} {} {} ",
                        marketData.szCode, marketData.nActionDay, marketData.nTime, marketData.nMatch,
                        marketData.iVolume,marketData.iTurnover,marketData.nHighLimited,marketData.nLowLimited,
                        marketData.nBidPrice[0],marketData.nBidVol[0],marketData.nBidPrice[1],marketData.nBidVol[1],
                        marketData.nBidPrice[2],marketData.nBidVol[2],marketData.nBidPrice[3],marketData.nBidVol[3],
                        marketData.nBidPrice[9],marketData.nBidVol[9],marketData.nAskPrice[0],marketData.nAskVol[0],
                        marketData.nAskPrice[1],marketData.nAskVol[1],marketData.nAskPrice[2],marketData.nAskVol[2],
                        marketData.nAskPrice[3],marketData.nAskVol[3],marketData.nAskPrice[9],marketData.nAskVol[9]
                    );
                    strcpy(windData.InstrumentID,marketData.szCode);
                    OnRtnDepthMarketData(&windData);
                }
            }
            bool checkIfExist(int code, int time, unordered_map<int, int> *data)
            {
                unique_lock<mutex> lock(mutex_);
                auto p = data->find(code);
                if ( p == data->end())
                {
                        data->insert({code,time});
                }
                else
                {
                    if (p->second == time)
                    {
                        return true;
                    }
                    else
                    {
                        data->at(code) = time;
                    }
                }
                return false;
            }
            void DealTdfIndexData(TDF_MSG *spi,int nItems)
            {
                TDF_INDEX_DATA* pIndex=(TDF_INDEX_DATA*)spi->pData;
                for(int i=0;i<nItems;i++)
                {
                    TDF_INDEX_DATA indexData = pIndex[i];
                    int code = atoi(indexData.szCode);
                    if (checkIfExist(code,indexData.nTime,&indexId2Stamp_))
                    {
                        continue;
                    }
                    WIND_MARKET_DATA windData;
                    windData.type=WIND_MARKET_DATA::INDEX_DATA;
                    windData.id=indexData;
                    strcpy(windData.InstrumentID,indexData.szCode);
                    OnRtnDepthMarketData(&windData);
                    logger_t::verbose( "Receive index:szCode:{},nActionDay:{},nTime:{},nLastIndex:{},iTotalVolume:{}　"
                        "iTurnover:{} nHighIndex:{} nLowIndex:{} nOpenIndex{} nPreCloseIndex{}",
                        indexData.szCode, indexData.nActionDay, indexData.nTime,indexData.nLastIndex,indexData.iTotalVolume,
                        indexData.iTurnover,indexData.nHighIndex,indexData.nLowIndex,indexData.nOpenIndex,
                        indexData.nPreCloseIndex);
                }
            }
        public:
            void RecvData(THANDLE hTdf, TDF_MSG* pMsgHead)
            {
                if(!pMsgHead)
                {
                    logger_t::info("[WIND]High MD: ~~~No data here!!!!");
                    return;
                }
                if (!pMsgHead->pData)
                {
                    logger_t::info("[WIND]High MD: No data here!!!!");
                    return ;
                }
                if(!pMsgHead->pAppHead)
                {
                    logger_t::info("[WIND]High MD: No pAppHead data here!!!!");
                    return ;
                }
                unsigned int nItemCount = pMsgHead->pAppHead->nItemCount;
                unsigned int nItemSize = pMsgHead->pAppHead->nItemSize;
                if (!nItemCount)
                {
                    assert(0);
                    logger_t::info("[WIND]High MD: No data here!!!!");
                    return ;
                }
                switch(pMsgHead->nDataType)
                {
                    case MSG_DATA_MARKET:
                        assert(nItemSize == sizeof(TDF_MARKET_DATA));
                        if(nItemSize == sizeof(TDF_MARKET_DATA))
                        {
                            DealTdfMarketData(pMsgHead, nItemCount);
                        }
                        else
                        {
                            logger_t::erro("[WIND] High Md: TDF_MARKET_DATA size error");
                        }
                        break;
                    case MSG_DATA_INDEX:
                        assert(nItemSize == sizeof(TDF_INDEX_DATA));
                        DealTdfIndexData(pMsgHead, nItemCount);
                        break;
                }
            }

            void RecvSys(THANDLE hTdf, TDF_MSG* pSysMsg)
            {
                if (!pSysMsg ||! hTdf)
                {
                    logger_t::info("[WIND]High Md Sys error info");
                    return;
                }
                logger_t::verbose("RecvSys");
                switch (pSysMsg->nDataType)
                {
                    case MSG_SYS_DISCONNECT_NETWORK:
                        {
                            logger_t::info("[WIND]High Md network disconnect");
                        }
                        break;
                    case MSG_SYS_CONNECT_RESULT:
                        {
                            TDF_CONNECT_RESULT* pConnResult = (TDF_CONNECT_RESULT*)pSysMsg->pData;
                            if (pConnResult && pConnResult->nConnResult)
                            {
                                logger_t::info("[WIND]High Md connect {}:{} user:{}, password:{} success!", pConnResult->szIp, pConnResult->szPort, pConnResult->szUser, pConnResult->szPwd);
                            }
                            else
                            {
                                logger_t::info("[WIND]High Md connect {}:{} user:{}, password:{} failed!", pConnResult->szIp, pConnResult->szPort, pConnResult->szUser, pConnResult->szPwd);
                            }
                        }
                        break;
                    case MSG_SYS_LOGIN_RESULT:
                        {
                            TDF_LOGIN_RESULT* pLoginResult = (TDF_LOGIN_RESULT*)pSysMsg->pData;
                            rsp_info_t rsp{0, ""};
                            rsp.ErrorID = 0;
                            loginrsp_field_t loginrsp{ };
                            if (pLoginResult && pLoginResult->nLoginResult)
                            {
                                logger_t::info("[WIND]High Md　login success！info:{}, nMarkets:{}", pLoginResult->szInfo , pLoginResult->nMarkets);
                            }
                            else
                            {
                                rsp.ErrorID = -1;
                                logger_t::info("[WIND]High Md　login fail，reason：{}", pLoginResult->szInfo);
                            }
                            OnRspUserLogin(&loginrsp, &rsp, 0, true);
                        }
                        break;
                    case MSG_SYS_CODETABLE_RESULT:
                        {
                            logger_t::verbose("MSG_SYS_CODETABLE_RESULT");
                            TDF_CODE_RESULT* pCodeResult = (TDF_CODE_RESULT*)pSysMsg->pData;
                            if (pCodeResult )
                            {
                                logger_t::verbose("[WIND]High Md receive code table：info:{}, number of market:{}", pCodeResult->szInfo, pCodeResult->nMarkets);
                                for (int i=0; i<pCodeResult->nMarkets; i++)
                                {
                                    logger_t::verbose("[WIND]High Md　market:{}, counts:{}, date:{}", pCodeResult->szMarket[i],
                                    pCodeResult->nCodeCount[i], pCodeResult->nCodeDate[i]);
                                    TDF_CODE* pCodeTable;
                                    unsigned int nItems;
                                    TDF_GetCodeTable(hTdf, pCodeResult->szMarket[i], &pCodeTable, &nItems);
                                    for (unsigned int i=0; i<nItems; i++)
                                    {
                                        TDF_CODE& code = pCodeTable[i];
                                        logger_t::verbose("[WIND]High Md　windcode:{}, code:{}, market:{}, name:{}, "
                                            "nType:{}",code.szWindCode, code.szCode, code.szMarket, code.szCNName, code.nType);
                                    }
                                    TDF_FreeArr(pCodeTable);

                                }
                            }
                        }
                        break;
                    case MSG_SYS_QUOTATIONDATE_CHANGE:
                        {
                            logger_t::verbose("MSG_SYS_QUOTATIONDATE_CHANGE");
                            TDF_QUOTATIONDATE_CHANGE* pChange = (TDF_QUOTATIONDATE_CHANGE*)pSysMsg->pData;
                            if (pChange)
                            {
                                logger_t::info("[WIND]High Md　receive quote date changed，auto reconnect！jys：{}, original date:{}, new date：{}", pChange->szMarket, pChange->nOldDate, pChange->nNewDate);
                            }
                        }
                        break;
                    case MSG_SYS_MARKET_CLOSE:
                        {
                            logger_t::verbose("MSG_SYS_MARKET_CLOSE");
                            TDF_MARKET_CLOSE* pCloseInfo = (TDF_MARKET_CLOSE*)pSysMsg->pData;
                            if (pCloseInfo)
                            {
                                logger_t::verbose("[WIND]High Md　close market:market:{}, time:{}, info:{}", pCloseInfo->szMarket, pCloseInfo->nTime, pCloseInfo->chInfo);
                            }
                        }
                        break;
                    case MSG_SYS_HEART_BEAT:
                        {
                            logger_t::verbose("[WIND]High Md　heartbeat");
                        }
                        break;
                    default:
                        logger_t::erro("[WIND]High Md error Sys message");
                        assert(0);
                        break;
                }
            }
        private:
            unordered_map<int, int> quoteId2Stamp_;
            unordered_map<int, int> indexId2Stamp_;
            mutex mutex_;
    };

    class md_api_t 
    {
        public:
            md_api_t(const std::string & exchange):
                spi_(nullptr),
                tdf_(nullptr, TDF_Close),
                exchange_(exchange),
                settings_(make_shared<TDF_OPEN_SETTING>())
            {
                transform(
                        exchange_.begin(),
                        exchange_.end(),
                        back_inserter(suffix_),
                        ::tolower);
            }
            ~md_api_t() 
            {
            }
            void Init() 
            {
                settings_->nReconnectCount = 99999999;
                settings_->nReconnectGap = 5;
                typedef void(*recv_func_t)(THANDLE, TDF_MSG*);
                settings_->pfnMsgHandler = (recv_func_t)(data_closure_->get_raw());
                settings_->pfnSysMsgNotify = (recv_func_t)(sys_closure_->get_raw());
                settings_->nProtocol = 0;
                settings_->szMarkets = exchange_.c_str();
                settings_->szSubScriptions = "1.sh";// reject subscribe data when tdf_open 
                settings_->nDate = 0;
                settings_->nTime = 0;
                settings_->nTypeFlags = DATA_TYPE_ALL;
                spi_->OnFrontConnected();
            }
            void RegisterSpi(_spi_i *pSpi)
            {
                spi_ = pSpi;
                data_closure_.reset(new closure_t(
                            &ffi_type_void,
                            {&ffi_type_pointer, &ffi_type_pointer},
                            [](ffi_cif*, void *ret, void **args, void *user)
                            {
                                static_cast<_spi_i*>(user)->RecvData(
                                        *static_cast<THANDLE*>(args[0]),
                                        *static_cast<TDF_MSG**>(args[1]));
                            },
                            spi_));
                sys_closure_.reset(new closure_t(
                            &ffi_type_void,
                            {&ffi_type_pointer, &ffi_type_pointer},
                            [](ffi_cif*, void *ret, void **args, void *user)
                            {
                                static_cast<_spi_i*>(user)->RecvSys(
                                        *static_cast<THANDLE*>(args[0]),
                                        *static_cast<TDF_MSG**>(args[1]));
                            },
                            spi_));
            }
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
                strcpy(settings_->szIp,  ip.c_str());
                strcpy(settings_->szPort, port.c_str());
            }

            int SubscribeMarketData(char **ppInstrumentID, int nCount) 
            {
                rsp_info_t rsp = {};
                instr_field_t instr = {};
                string substr;
                for (int i = 0; i < nCount; ++i)
                {
                    instr.InstrumentID = ppInstrumentID[i];
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                    substr += string(ppInstrumentID[i]) + "." + suffix_;
                    if(i < nCount-1)
                    {
                        substr+=";";
                    }
                }
                return TDF_SetSubscription(tdf_.get(), substr.c_str(), SUBSCRIPTION_ADD);
            }

            int UnSubscribeMarketData(char *ppInstrumentID[], int nCount) 
            {
                string substr;
                for (int i = 0; i < nCount; ++i)
                {
                    substr += string(ppInstrumentID[i]) + "." + suffix_;
                    if(i < nCount-1)
                    {
                        substr+=";";
                    }
                }
                return TDF_SetSubscription(tdf_.get(), substr.c_str(), SUBSCRIPTION_DEL);
            }
            void Release() 
            {
            }

            int ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
            {
                strcpy(settings_->szUser, pReqUserLoginField->UserID);
                strcpy(settings_->szPwd,  pReqUserLoginField->Password);
                TDF_ERR nErr = TDF_ERR_SUCCESS;
                tdf_.reset(TDF_Open(settings_.get(), &nErr));
                if (!tdf_)
                {
                    logger_t::erro("TDF_Open return error {}", nErr);
                    return nErr;
                }
                return 0;
            }
        private:
            unique_ptr<closure_t> data_closure_;
            unique_ptr<closure_t> sys_closure_;
            _spi_i * spi_;
            unique_ptr<void, int(*)(THANDLE)> tdf_;
            std::string exchange_;
            std::string suffix_;
            std::string substr_;
            shared_ptr<TDF_OPEN_SETTING> settings_;
    };

    typedef md_exchange_imp_t<
        md_api_t,
        _spi_i,
        login_field_t,
        loginrsp_field_t,
        instr_field_t,
        WIND_MARKET_DATA,
        rsp_info_t,
        to_wind_market_data_t<WIND_MARKET_DATA>> _impt;
}

class md_exchange_t::exchange_imp_t: private _impt 
{
    public:
        exchange_imp_t(
                const string & ip,
                const string & user,
                const string & password,
                const std::string exchange,
                const size_t &thread) :
            _impt(ip, "", user, password, thread, vector<uint32_t> { },
            vector<uint32_t> { }, [exchange]()
            {
                return new md_api_t(exchange);
            }) 
        {
        }
        using _impt::send;
};

md_exchange_t::md_exchange_t(
        const string & ip,
        const string & user,
        const string & password,
        const std::string exchange,
        const size_t &thread) :
    impl_(new exchange_imp_t(ip, user, password, exchange, thread)) 
{
}

md_exchange_t::~md_exchange_t() 
{
}

void md_exchange_t::send(msg_t & req, shared_ptr<receptor_i> recptor) 
{
    return impl_->send(req, recptor);
}
