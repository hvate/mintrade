/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 用 USTP 的 MduserApi（经 md_api_t 包一层）实例化 FTDC 行情模板。
 */
#include "md_exchange_t.h"
#include "USTPFtdcMduserApi.h"

#include <ploutus/log/logger_t.h>
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>

using namespace ustp;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;

namespace
{
    class md_api_t
    {
           private:
              md_api_t()
                : phost_(CUstpFtdcMduserApi::CreateFtdcMduserApi())
              {
              }

           public:
              static md_api_t* CreateFtdcMdApi()
              {
                 return new md_api_t;
              }

              ~md_api_t()
              {
                 phost_->Release();
              }

              int SubscribeMarketData(char* ppInstrumentID[], int nCount)
              {
                 return phost_->SubMarketData(ppInstrumentID, nCount);
              }

              int UnSubscribeMarketData(char* ppInstrumentID[], int nCount)
              {
                 return phost_->UnSubMarketData(ppInstrumentID, nCount);
              }

              void Release()
              {
                 delete this;
              }

              void Init()
              {
                 phost_->Init();
              }

              void RegisterFront(char* pszFrontAddress)
              {
                  phost_->SubscribeMarketDataTopic(21001, USTP_TERT_QUICK);
                  phost_->RegisterFront(pszFrontAddress);
              }

              void RegisterSpi(CUstpFtdcMduserSpi* pSpi)
              {
                  phost_->RegisterSpi(pSpi);
              }

              int ReqUserLogin(CUstpFtdcReqUserLoginField* pReqUserLoginField, int nRequestID)
              {
                 return phost_->ReqUserLogin(pReqUserLoginField, nRequestID);
              }

        private:
            CUstpFtdcMduserApi* phost_;
    };

    typedef md_exchange_imp_t<
        md_api_t,
        CUstpFtdcMduserSpi,
        CUstpFtdcReqUserLoginField,
        CUstpFtdcRspUserLoginField,
        CUstpFtdcSpecificInstrumentField,
        CUstpFtdcDepthMarketDataField,
        CUstpFtdcRspInfoField,
        to_ex_market_data_t<CUstpFtdcDepthMarketDataField>> _imp_t;
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
    	exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const size_t& threads)
       : _imp_t(ip, broker, user, password, threads)
    	{
    	}

        using _imp_t::send;
        using _imp_t::shutdown;
};

void md_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const size_t& threads)
  : impl_(new exchange_imp_t(ip, broker, user, password, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::shutdown()
{
    impl_->shutdown();
}
