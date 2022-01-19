/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#include "md_exchange_t.h"
#include "DFITCMdApi.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <string>
#include <atomic>

using namespace dfitc;
using namespace ploutus::exchange::ftdc;
using namespace DFITCXSPEEDMDAPI;
using ploutus::protobuf::msg_t;

namespace
{
    struct XSPEED_MARKET_DATA
    {
        char InstrumentID[32];
        DFITCDepthMarketDataField data;
    };

    struct login_field_t
    {
        DFITCAccountIDType                  BrokerID;
        DFITCAccountIDType                  UserID;
        DFITCPasswdType                     Password;
    };

    struct rsp_info_t 
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    struct converXSPEED
    {
        static std::string to_date(const DFITCDepthMarketDataField & data)
        {
            return calendar_time_t::local_time().date_str();
        }

        static std::string to_time(const DFITCDepthMarketDataField & data)
        {
            std::ostringstream oss;
            std::string time = sizeof(data.UpdateTime) == 8
                ? std::string(data.UpdateTime, data.UpdateTime + 8)
                : std::string(data.UpdateTime);
            oss << time
                << '.'
                << std::setfill('0') << std::setw(3)
                << static_cast<uint16_t>(data.UpdateMillisec);
            return oss.str();
        }

        void operator() (
            market_data_t & to,
            const XSPEED_MARKET_DATA & from,
            uint64_t nano_since_epoch)
        {
            to.set_contract(from.InstrumentID);
            to.mutable_timestamps()->set_exchange(calendar_time_t(to_date(from.data), to_time(from.data)).nano_since_epoch());
            to.mutable_timestamps()->set_dataserver(nano_since_epoch);
            to.set_lastprice(from.data.lastPrice);
            to.set_volume(from.data.Volume);
            to.set_turnover(from.data.turnover);
            to.set_openinterest(from.data.openInterest);
            to.set_tradingday(from.data.tradingDay);
            to.clear_ask();
            to.clear_bid();
            auto bid=to.add_bid();
            bid->set_price(from.data.BidPrice1);
            bid->set_volume(from.data.BidVolume1);
            bid = to.add_bid();
            bid->set_price(from.data.BidPrice2);
            bid->set_volume(from.data.BidVolume2);
            bid = to.add_bid();
            bid->set_price(from.data.BidPrice3);
            bid->set_volume(from.data.BidVolume3);
            bid = to.add_bid();
            bid->set_price(from.data.BidPrice4);
            bid->set_volume(from.data.BidVolume4);
            bid = to.add_bid();
            bid->set_price(from.data.BidPrice5);
            bid->set_volume(from.data.BidVolume5);
            auto ask = to.add_ask();
            ask->set_price(from.data.AskPrice1);
            ask->set_volume(from.data.AskVolume1);
            ask=to.add_ask();
            ask->set_price(from.data.AskPrice2);
            ask->set_volume(from.data.AskVolume2);
            ask=to.add_ask();
            ask->set_price(from.data.AskPrice3);
            ask->set_volume(from.data.AskVolume3);
            ask=to.add_ask();
            ask->set_price(from.data.AskPrice4);
            ask->set_volume(from.data.AskVolume4);
            ask=to.add_ask();
            ask->set_price(from.data.AskPrice5);
            ask->set_volume(from.data.AskVolume5);
        }
    };

    class md_api_t
    {
       private:
          md_api_t()
             : phost_(DFITCMdApi::CreateDFITCMdApi()),
               req_id_(0)
          {
          }

       public:
          static md_api_t * CreateFtdcMdApi()
          {
             return new md_api_t;
          }

          ~md_api_t()
          {
             phost_->Release();
          }

          int SubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
             return phost_->SubscribeMarketData(ppInstrumentID, nCount, req_id_++);
          }

          int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
             return phost_->UnSubscribeMarketData(ppInstrumentID, nCount, req_id_++);
          }
          void Release()
          {
              delete this;
          }
          void Init()
          {
             phost_->Init(front_addr_, spi_);
          }
          void RegisterFront(char *pszFrontAddress)
          {
              front_addr_ = pszFrontAddress;
          }
          void RegisterSpi(DFITCMdSpi *pSpi)
          {
              spi_ = pSpi;
          }
          int ReqUserLogin(login_field_t *pReqUserLoginField, int)
          {
              DFITCUserLoginField login = {};
              login.lRequestID = req_id_++;
              strcpy_s(login.accountID, pReqUserLoginField->UserID);
              strcpy_s(login.passwd, pReqUserLoginField->Password);
              return phost_->ReqUserLogin(&login);
          }
    private:
        DFITCMdApi * phost_;
        DFITCMdSpi * spi_;
        char * front_addr_;
        std::atomic<long> req_id_;
    };

    class md_spi_t: public DFITCMdSpi
    {
        virtual void OnRspSubMarketData(
                DFITCSpecificInstrumentField *pSpecificInstrument,
                rsp_info_t *pRspInfo,
                int nRequestID,
                bool bIsLast) = 0;
        virtual void OnRtnDepthMarketData(
                XSPEED_MARKET_DATA * pDepthMarketData) = 0;
        virtual void OnRspUserLogin(
                    DFITCUserLoginInfoRtnField *pRspUserLogin,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

        virtual void OnRspSubMarketData(
                struct DFITCSpecificInstrumentField * pSpecificInstrument,
                struct DFITCErrorRtnField * pRspInfo) final
        {
            rsp_info_t rsp{};
            if (pRspInfo)
            {
                rsp.ErrorID = pRspInfo->nErrorID;
                strcpy(rsp.ErrorMsg, pRspInfo->errorMsg);
            }
            OnRspSubMarketData(pSpecificInstrument, &rsp, 0, true);
        }

        virtual void OnMarketData(
                struct DFITCDepthMarketDataField * pMarketDataField) final
        {
            XSPEED_MARKET_DATA xspeed_data;
            xspeed_data.data = *pMarketDataField;
            strcpy(xspeed_data.InstrumentID, pMarketDataField->instrumentID);
            OnRtnDepthMarketData(&xspeed_data);
        }

        virtual void OnRspUserLogin(
                struct DFITCUserLoginInfoRtnField * pRspUserLogin,
                struct DFITCErrorRtnField * pRspInfo) final
        {
            rsp_info_t rsp{};
            if (pRspInfo)
            {
                rsp.ErrorID = pRspInfo->nErrorID;
                strcpy(rsp.ErrorMsg, pRspInfo->errorMsg);
            }
            OnRspUserLogin(pRspUserLogin, &rsp, 0, true);
        }
    };

    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        login_field_t,
        DFITCUserLoginInfoRtnField,
        DFITCSpecificInstrumentField,
        XSPEED_MARKET_DATA,
        rsp_info_t,
        converXSPEED> _imp_t;

}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(
		const std::string & ip,
		const std::string & broker,
		const std::string & user,
		const std::string & password,
        const size_t & threads)
        : _imp_t(ip, broker, user, password, threads)
	{
	}

    using _imp_t::send;
};

void md_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(
	const std::string & ip,
	const std::string & broker,
	const std::string & user,
	const std::string & password,
    const size_t & threads):
	impl_(new exchange_imp_t(ip, broker, user, password, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
