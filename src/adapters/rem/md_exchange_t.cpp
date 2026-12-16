/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 把 REM 的 EESQuoteApi 包成 FTDC 行情模板要的 API / SPI，再实例化模板；字段映射见 md_mapping_t.h。
 */

#include "EESQuoteApi.h"
#include "md_mapping_t.h"
#include "md_exchange_t.h"

#include <ploutus/log/logger_t.h>
#include <ploutus/utils/cstr_copy.h>
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>

using namespace rem;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;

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
              md_api_t(const std::string& exchange)
                : exchange_(exchange == "sh" ? EQS_SH_STOCK : EQS_FUTURE), phost_(CreateEESQuoteApi())
              {
              }

              ~md_api_t()
              {
                  phost_->DisConnServer();
                  DestroyEESQuoteApi(phost_);
              }

              int SubscribeMarketData(char* ppInstrumentID[], int nCount)
              {
                  for (int i = 0; i < nCount; ++i)
                  {
                      phost_->RegisterSymbol(exchange_, ppInstrumentID[i]);
                  }
                  return 0;
              }

              int UnSubscribeMarketData(char* ppInstrumentID[], int nCount)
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
              void RegisterFront(char* pszFrontAddress)
              {
                  std::string ip = pszFrontAddress;
                  if (ip.substr(0, 6) == "tcp://") ip = ip.substr(6);

                  uint16_t port = 40006;
                  auto pos = ip.find(':');
                  if (pos != std::string::npos) port = stoi(ip.substr(pos + 1));

                  ip = ip.substr(0, pos);
                  ploutus::utils::copy_cstr(tcp_.m_eqsIp, ip);
                  tcp_.m_eqsPort = port;
              }

              void RegisterSpi(EESQuoteEvent* pSpi)
              {
                  spi_ = pSpi;
              }

              int ReqUserLogin(login_field_t* pReqUserLoginField, int nRequestID);

        private:
            EesEqsIntrumentType exchange_;
            EESQuoteApi* phost_;
            EESQuoteEvent* spi_;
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

    class md_spi_t : public EESQuoteEvent
    {
        public:
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int nReason) = 0;
            virtual void OnRtnDepthMarketData(EESMarketDepthQuoteData* pDepthMarketData) = 0;
            virtual void OnRspSubMarketData(instr_field_t* pSpecificInstrument, rsp_info_t* pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspUserLogin(loginrsp_field_t* pRspUserLogin, rsp_info_t* pRspInfo, int nRequestID, bool bIsLast) = 0;

            virtual void OnSymbolRegisterResponse(EesEqsIntrumentType, const char* pSymbol, bool bSuccess) override
            {
                rsp_info_t rsp{bSuccess ? 0 : -1, ""};
                instr_field_t instr{};
                ploutus::utils::copy_cstr(instr.InstrumentID, pSymbol);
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

            // 断线通知不带原因码，按 -1 转给模板；再连上时会重新登录，模板据此补订
            virtual void OnEqsDisconnected() override
            {
                OnFrontDisconnected(-1);
            }

            virtual void OnLoginResponse(bool bSuccess, const char* pReason) override
            {
                rsp_info_t rsp{bSuccess ? 0 : -1, ""};
                loginrsp_field_t loginrsp{};
                if (!bSuccess)
                {
                    PLOUTUS_LOGE("[rem] Rem Loggin Failed: Error Message - {}", pReason);
                }

                OnRspUserLogin(&loginrsp, &rsp, 0, true);
            }
    };

    void md_api_t::Init()
    {
        std::vector<EqsTcpInfo> tcps{tcp_};
        phost_->ConnServer(tcps, spi_);
    }

    int md_api_t::ReqUserLogin(login_field_t* pReqUserLoginField, int nRequestID)
    {
        EqsLoginParam param;
        ploutus::utils::copy_cstr(param.m_loginId, pReqUserLoginField->UserID);
        ploutus::utils::copy_cstr(param.m_password, pReqUserLoginField->Password);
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
        to_l5_market_data_t<EESMarketDepthQuoteData>> _imp_t;
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
    	exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& threads)
       : _imp_t(ip, broker, user, password, threads, std::vector<uint32_t>{}, std::vector<uint32_t>{}, [exchange]() { return new md_api_t(exchange); })
    	{
    	}

        using _imp_t::send;
        using _imp_t::shutdown;
};

void md_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& threads)
  : impl_(new exchange_imp_t(ip, broker, user, password, exchange, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::shutdown()
{
    impl_->shutdown();
}
