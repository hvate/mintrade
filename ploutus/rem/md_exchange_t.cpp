/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "md_exchange_t.h"
#include "EESQuoteApi.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/log/logger_t.h>
#include <string>

using namespace rem;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;
using namespace std;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct md_traits<EESMarketDepthQuoteData>
            {
                static string to_date(const EESMarketDepthQuoteData & data)
                {
                    return string(data.TradingDay);
                }
                static string to_time(const EESMarketDepthQuoteData & data)
                {
                    ostringstream oss;
                    string time = sizeof(data.UpdateTime) == 8
                        ? string(data.UpdateTime, data.UpdateTime + 8)
                        : string(data.UpdateTime);
                    oss << time
                        << '.'
                        << setfill('0') << setw(3)
                        << static_cast<uint16_t>(data.UpdateMillisec);
                    return oss.str();
                }
            };
            template<>
            struct md_day_traits<EESMarketDepthQuoteData>
            {
                static string to_trade_day(const EESMarketDepthQuoteData & data)
                {
                    return md_traits<EESMarketDepthQuoteData>::to_date(data);
                }
            };
        }
    }
}
namespace
{
    struct login_field_t
    {
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };
    class md_spi_t;
    class md_api_t
    {
       public:
          md_api_t(const std::string & exchange)
             //: exchange_(exchange == "sh" ? EQS_SH_STOCK : EQS_SZ_STOCK),
             : exchange_(exchange == "sh" ? EQS_SH_STOCK : EQS_FUTURE),
             phost_(CreateEESQuoteApi())
          {
          }
          ~md_api_t()
          {
              phost_->DisConnServer();
              DestroyEESQuoteApi(phost_);
          }
          int SubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
              for (int i = 0; i < nCount; ++i)
              {
                  phost_->RegisterSymbol(exchange_, ppInstrumentID[i]);
              }
              return 0;
          }

          int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
              for (int i = 0; i < nCount; ++i)
              {
                  phost_->UnregisterSymbol(exchange_, ppInstrumentID[i]);
              }
              return 0;
          }
          void Release()
          {
             delete this;
          }
          void Init();
          void RegisterFront(char *pszFrontAddress)
          {
              string ip = pszFrontAddress;
              if (ip.substr(0, 6) == "tcp://")
              {
                  ip = ip.substr(6);
              }
              uint16_t port = 40006;
              auto pos = ip.find(':');
              if (pos != string::npos)
              {
                  port = stoi(ip.substr(pos + 1));
              }
              ip = ip.substr(0, pos);
              strcpy(tcp_.m_eqsIp, ip.c_str());
              tcp_.m_eqsPort = port;
          }
          void RegisterSpi(EESQuoteEvent *pSpi)
          {
              spi_ = pSpi;
          }
          int ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID);
    private:
        EesEqsIntrumentType exchange_;
        EESQuoteApi * phost_;
        EESQuoteEvent * spi_;
        EqsTcpInfo tcp_;
    };

    struct loginrsp_field_t
    {
    };

    struct instr_field_t
    {
        char InstrumentID[64];
    };

    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    class md_spi_t: public EESQuoteEvent
    {
        public:
            virtual void OnRspSubMarketData(
                    instr_field_t *pSpecificInstrument,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(
                    EESMarketDepthQuoteData * pDepthMarketData) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t *pRspUserLogin,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnSymbolRegisterResponse(EesEqsIntrumentType, const char* pSymbol, bool bSuccess) override
            {
                rsp_info_t rsp{bSuccess ? 0 : -1, ""};
                instr_field_t instr{};
                strcpy(instr.InstrumentID, pSymbol);
                OnRspSubMarketData(&instr, &rsp, 0, true);
            }

            virtual void OnQuoteUpdated(EesEqsIntrumentType, EESMarketDepthQuoteData* pDepthQuoteData) override
            {
                OnRtnDepthMarketData(pDepthQuoteData);
            }

            virtual void OnEqsConnected() override
            {
                OnFrontConnected();
            }

            virtual void OnLoginResponse(bool bSuccess, const char* pReason) override
            {
                rsp_info_t rsp{bSuccess ? 0 : -1, ""};
                loginrsp_field_t loginrsp{};
                if (!bSuccess)
                {
                    logger_t::erro("Rem Loggin Failed: Error Message - {}",
                            pReason);
                }
                OnRspUserLogin(&loginrsp, &rsp, 0, true);
            }
    };

    void md_api_t::Init()
    {
        vector<EqsTcpInfo> tcps{tcp_};
        phost_->ConnServer(tcps, spi_);
    }

    int md_api_t::ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
    {
        EqsLoginParam param;
        strcpy(param.m_loginId, pReqUserLoginField->UserID);
        strcpy(param.m_password, pReqUserLoginField->Password);
        phost_->LoginToEqs(param);
        return 0;
    }

    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        login_field_t,
        loginrsp_field_t,
        instr_field_t,
        EESMarketDepthQuoteData,
        rsp_info_t,
        to_ex_market_data_t<EESMarketDepthQuoteData>> _imp_t;
}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(
		const string & ip,
		const string & broker,
		const string & user,
		const string & password,
		const string & exchange,
        const size_t & threads)
        : _imp_t(ip, broker, user, password, threads,
                vector<uint32_t>{}, vector<uint32_t>{},
                [exchange]()
                {
                    return new md_api_t(exchange);
                })
	{
	}

    using _imp_t::send;
};

void md_exchange_t::send(msg_t & req, shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(
	const string & ip,
	const string & broker,
	const string & user,
	const string & password,
    const string & exchange,
    const size_t & threads):
	impl_(new exchange_imp_t(ip, broker, user, password, exchange, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
