/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "md_exchange_t.h"
#include "xtp_quote_api.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/log/logger_t.h>
#include <string>

using namespace XTP::API;
using namespace xtp;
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
            struct md_traits<XTPMD>
            {
                static string to_date(const XTPMD & data)
                {
                    return to_string(data.data_time).substr(0, 8);
                }
                static string to_time(const XTPMD & data)
                {
                    auto time = to_string(data.data_time).substr(8);
                    time.insert(6, ".");
                    time.insert(4, ":");
                    time.insert(2, ":");
                    return time;
                }
            };
            template<>
            struct md_day_traits<XTPMD>
            {
                static string to_trade_day(const XTPMD & data)
                {
                    return md_traits<XTPMD>::to_date(data);
                }
            };
            template<>
            struct to_market_data_t<XTPMD>
            {
                public:
                    void operator() (
                            market_data_t & to,
                            const XTPMD & from,
                            uint64_t nano_since_epoch)
                    {
                        to.set_contract(from.InstrumentID);
                        to.mutable_timestamps()->set_exchange(
                                calendar_time_t(
                                    md_traits<XTPMD>::to_date(from),
                                    md_traits<XTPMD>::to_time(from))
                                .nano_since_epoch());
                        to.mutable_timestamps()->set_dataserver(
                                nano_since_epoch);
                        to.set_lastprice(from.LastPrice);
                        to.set_volume(from.Volume);
                        to.set_turnover(from.Turnover);
                        to.set_openinterest(from.OpenInterest);
                        if (to.bid_size() > 1)
                        {
                            to.clear_bid();
                        }
                        auto bid =
                            to.bid_size() > 0
                            ? to.mutable_bid(0)
                            : to.add_bid();
                        bid->set_price(from.BidPrice1);
                        bid->set_volume(from.BidVolume1);
                        if (to.ask_size() > 1)
                        {
                            to.clear_ask();
                        }
                        auto ask =
                            to.ask_size() > 0
                            ? to.mutable_ask(0)
                            : to.add_ask();
                        ask->set_price(from.AskPrice1);
                        ask->set_volume(from.AskVolume1);
                        to.set_tradingday(md_day_traits<XTPMD>::to_trade_day(from));
                        to.set_max_price(from.UpperLimitPrice);
                        to.set_min_price(from.LowerLimitPrice);
                        to.set_open_price(from.open_price);
                        to.set_highest_price(from.high_price);
                        to.set_lowest_price(from.low_price);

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
          md_api_t(const std::string & exchange, uint8_t clientid)
             : exchange_(exchange == "sh" ? XTP_EXCHANGE_SH : XTP_EXCHANGE_SZ),
             phost_(QuoteApi::CreateQuoteApi(clientid, ".", XTP_LOG_LEVEL_ERROR))
          {
          }
          ~md_api_t()
          {
              phost_->Logout();
              phost_->Release();
          }
          int SubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
             return phost_->SubscribeMarketData(ppInstrumentID, nCount, exchange_);
          }

          int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
             return phost_->UnSubscribeMarketData(ppInstrumentID, nCount, exchange_);
          }
          void Release()
          {
             delete this;
          }
          void Init();
          void RegisterFront(char *pszFrontAddress)
          {
              ip_ = pszFrontAddress;
              if (ip_.substr(0, 6) == "tcp://")
              {
                  ip_ = ip_.substr(6);
              }
              port_ = 6001;
              auto pos = ip_.find(':');
              if (pos != string::npos)
              {
                  port_ = stoi(ip_.substr(pos + 1));
              }
              ip_ = ip_.substr(0, pos);
          }
          void RegisterSpi(QuoteSpi *pSpi)
          {
              spi_ = pSpi;
              phost_->RegisterSpi(pSpi);
          }
          int ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID);
    private:
        XTP_EXCHANGE_TYPE exchange_;
        QuoteApi * phost_;
        QuoteSpi * spi_;
        std::string ip_;
        int port_;
    };

    struct loginrsp_field_t
    {
    };

    class md_spi_t: public QuoteSpi
    {
        public:
            virtual void OnRspSubMarketData(
                    XTPST *pSpecificInstrument,
                    XTPRI *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(
                    XTPMD * pDepthMarketData) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t *pRspUserLogin,
                    XTPRI *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnSubMarketData(XTPST *ticker, XTPRI *error_info, bool is_last) final
            {
                static XTPRI noError{};
                if (!error_info)
                {
                    error_info = &noError;
                }
                OnRspSubMarketData(ticker, error_info, 0, is_last);
            };

            virtual void OnMarketData(XTPMD *market_data) final
            {
                OnRtnDepthMarketData(market_data);
            }
    };

    void md_api_t::Init()
    {
        static_cast<md_spi_t*>(spi_)->OnFrontConnected();
    }

    int md_api_t::ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
    {
        auto result = phost_->Login(
                ip_.c_str(),
                port_,
                pReqUserLoginField->UserID,
                pReqUserLoginField->Password,
                XTP_PROTOCOL_TCP);
        static loginrsp_field_t rsp{};
        static XTPRI noError{};
        XTPRI * error = result == 0 ? &noError : phost_->GetApiLastError();
        static_cast<md_spi_t*>(spi_)->OnRspUserLogin(&rsp, error, 0, true);
        return result;
    }

    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        login_field_t,
        loginrsp_field_t,
        XTPST,
        XTPMD,
        XTPRI,
        to_market_data_t<XTPMD>> _imp_t;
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
                [broker, exchange]()
                {
                    return new md_api_t(exchange, stoi(broker));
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
