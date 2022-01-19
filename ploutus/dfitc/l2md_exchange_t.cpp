/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#include "l2md_exchange_t.h"
#include "DFITCL2Api.h"
#include <protobuf/market_data_t.pb.h>
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <string>
#include <atomic>
#include <thread>
#include <chrono>

using namespace dfitc;
using namespace ploutus::exchange::ftdc;
using namespace DFITC_L2;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;

namespace
{
    struct L2DFITC_MARKET_DATA
    {
        char InstrumentID[32];
        MDBestAndDeep data;
    };

    struct converL2DFITC
    {
        static std::string to_date(const MDBestAndDeep & data)
        {
            return std::string(data.TradeDate);
        }

        static std::string to_time(const MDBestAndDeep & data)
        {
            return std::string(data.GenTime);
        }

        void operator() (
            market_data_t & to,
            const L2DFITC_MARKET_DATA & from,
            uint64_t nano_since_epoch)
        {
            to.set_contract(from.InstrumentID);
            to.mutable_timestamps()->set_exchange(calendar_time_t(to_date(from.data), to_time(from.data)).nano_since_epoch());
            to.mutable_timestamps()->set_dataserver(nano_since_epoch);
            to.set_lastprice(from.data.LastPrice);
            to.set_volume(from.data.MatchTotQty);
            to.set_turnover(from.data.Turnover);
            to.set_openinterest(from.data.OpenInterest);
            to.set_tradingday(from.data.TradeDate);
            to.clear_ask();
            to.clear_bid();
            auto bid=to.add_bid();
            bid->set_price(from.data.BuyPriceOne);
            bid->set_volume(from.data.BuyQtyOne);
            bid = to.add_bid();
            bid->set_price(from.data.BuyPriceTwo);
            bid->set_volume(from.data.BuyQtyTwo);
            bid = to.add_bid();
            bid->set_price(from.data.BuyPriceThree);
            bid->set_volume(from.data.BuyQtyThree);
            bid = to.add_bid();
            bid->set_price(from.data.BuyPriceFour);
            bid->set_volume(from.data.BuyQtyFour);
            bid = to.add_bid();
            bid->set_price(from.data.BuyPriceFive);
            bid->set_volume(from.data.BuyQtyFive);
            auto ask = to.add_ask();
            ask->set_price(from.data.SellPriceOne);
            ask->set_volume(from.data.SellQtyOne);
            ask=to.add_ask();
            ask->set_price(from.data.SellPriceTwo);
            ask->set_volume(from.data.SellQtyTwo);
            ask=to.add_ask();
            ask->set_price(from.data.SellPriceThree);
            ask->set_volume(from.data.SellQtyThree);
            ask=to.add_ask();
            ask->set_price(from.data.SellPriceFour);
            ask->set_volume(from.data.SellQtyFour);
            ask=to.add_ask();
            ask->set_price(from.data.SellPriceFive);
            ask->set_volume(from.data.SellQtyFive);
            ask=to.add_ask();
        }
    };

    struct login_field_t
    {
        INT1 BrokerID[30];
        INT1 UserID[30];
        INT1 Password[30];
    };

    struct login_rsp_t
    {
    };

    struct instrument_t
    {
        char *InstrumentID;
    };

    class md_api_t
    {
       private:
          md_api_t()
             : phost_(DFITCL2Api::CreateDFITCMdApi()),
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
              DFITCL2Api::DestoryDFITCMdApi(phost_);
          }

          int SubscribeMarketData(char *ppInstrumentID[], int nCount);

          int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
             return phost_->UnSubscribeMarketData(ppInstrumentID, nCount);
          }

          void Release()
          {
              delete this;
          }

          void Init()
          {
             phost_->Connect(front_addr_, spi_, front_addr_[0] == 't');
          }

          void RegisterFront(char *pszFrontAddress)
          {
              front_addr_ = pszFrontAddress;
          }

          void RegisterSpi(DFITCL2Spi *pSpi)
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
        DFITCL2Api * phost_;
        DFITCL2Spi * spi_;
        char * front_addr_;
        std::atomic<long> req_id_;
    };

    class md_spi_t: public DFITCL2Spi
    {
        public:
            virtual void OnFrontConnected() = 0;
            virtual void OnRspSubMarketData(
                    instrument_t *pSpecificInstrument,
                    ErrorRtnField *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(
                    L2DFITC_MARKET_DATA * pDepthMarketData) = 0;
            virtual void OnRspUserLogin(
                    login_rsp_t *pRspUserLogin,
                    ErrorRtnField *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnRspSubscribeMarketData(
                    struct ErrorRtnField * pRspInfo) final
            {
                static ErrorRtnField noError{};
                if (!pRspInfo)
                {
                    pRspInfo = &noError;
                }
                error_ = *pRspInfo;
                rsp_ = true;
            }

            void ClearRspSubMarket()
            {
                rsp_ = false;
            }

            void WaitRspSubMarket(struct ErrorRtnField &error)
            {
                for (int i = 0; i < 50; ++i)
                {
                    if (rsp_)
                    {
                        break;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                }
                error = error_;
                if (!rsp_)
                {
                    error.ErrorID = 1;
                }
            }

            virtual void OnConnected() override
            {
                OnFrontConnected();
            }

            virtual void OnBestAndDeep(
                    struct MDBestAndDeep * const pMarketDataField) final
            {
                L2DFITC_MARKET_DATA l2Data = {};
                l2Data.data = *pMarketDataField;
                strcpy(l2Data.InstrumentID, pMarketDataField->Contract);
                OnRtnDepthMarketData(&l2Data);
            }

            virtual void OnRspUserLogin(
                    struct ErrorRtnField * pRspInfo) final
            {
                static login_rsp_t rsp{};
                static ErrorRtnField noError{};
                if (!pRspInfo)
                {
                    pRspInfo = &noError;
                }
                OnRspUserLogin(&rsp, pRspInfo, 0, true);
            }
        private:
            std::atomic<bool> rsp_;
            ErrorRtnField error_;
    };

    int md_api_t::SubscribeMarketData(char *ppInstrumentID[], int nCount)
    {
        auto spi = static_cast<md_spi_t*>(spi_);
        spi->ClearRspSubMarket();
        auto result = phost_->SubscribeMarketData(ppInstrumentID, nCount);
        if (!result)
        {
            ErrorRtnField error;
            spi->WaitRspSubMarket(error);
            for (int i = 0; i < nCount; ++i)
            {
                instrument_t instr{ppInstrumentID[i]};
                spi->OnRspSubMarketData(&instr, &error, 0, true);
            }
        }
        return result;
    }

    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        login_field_t,
        login_rsp_t,
        instrument_t,
        L2DFITC_MARKET_DATA,
        struct ErrorRtnField,
        converL2DFITC> _imp_t;

}

class l2md_exchange_t::exchange_imp_t : private _imp_t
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

void l2md_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

l2md_exchange_t::l2md_exchange_t(
	const std::string & ip,
	const std::string & broker,
	const std::string & user,
	const std::string & password,
    const size_t & threads):
	impl_(new exchange_imp_t(ip, broker, user, password, threads))
{
}

l2md_exchange_t::~l2md_exchange_t()
{
}
