/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_exchange_t.h"
#include "SecurityFtdcL2MDUserApi.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/time/clock_time_t.h>
#include <string>

_USING_LTS_NS_
using namespace lts_l2;
using namespace ploutus::exchange::ftdc;
using ploutus::time::clock_time_t;

namespace
{
    class md_spi_t : public CSecurityFtdcL2MDUserSpi
    {
    public:
        virtual void OnRspSubMarketData(
            CSecurityFtdcSpecificInstrumentField *pSpecificInstrument,
            CSecurityFtdcRspInfoField *pRspInfo,
            int nRequestID,
            bool bIsLast) = 0;
        virtual void OnRtnDepthMarketData(
            CSecurityFtdcL2MarketDataField *pDepthMarketData) = 0;
    public:
        virtual void OnRspSubL2MarketData(
            CSecurityFtdcSpecificInstrumentField *pSpecificInstrument,
            CSecurityFtdcRspInfoField *pRspInfo,
            int nRequestID,
            bool bIsLast) override final
        {
            OnRspSubMarketData(pSpecificInstrument, pRspInfo, nRequestID, bIsLast);
        }
        virtual void OnRtnL2MarketData(CSecurityFtdcL2MarketDataField *pL2MarketData)
        {
            OnRtnDepthMarketData(pL2MarketData);
        }
    };
    class md_api_t
    {
    public:
        md_api_t(const string & exchange)
            : phost_(CSecurityFtdcL2MDUserApi::CreateFtdcL2MDUserApi()),
            exchange_(exchange)
        {
        }
        ~md_api_t()
        {
            phost_->Release();
        }
        int SubscribeMarketData(char *ppInstrumentID[], int nCount)
        {
            return phost_->SubscribeL2MarketData(ppInstrumentID, nCount, &exchange_[0]);
        }

        int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
        {
            return phost_->UnSubscribeL2MarketData(ppInstrumentID, nCount, &exchange_[0]);
        }
        void Release()
        {
            delete this;
        }
        void Init()
        {
            phost_->Init();
        }
        void RegisterFront(char *pszFrontAddress)
        {
            phost_->RegisterFront(pszFrontAddress);
        }
        void RegisterSpi(CSecurityFtdcL2MDUserSpi *pSpi)
        {
            phost_->RegisterSpi(pSpi);
        }
        int ReqUserLogin(CSecurityFtdcUserLoginField *pReqUserLoginField, int nRequestID)
        {
            return phost_->ReqUserLogin(pReqUserLoginField, nRequestID);
        }
    private:
        CSecurityFtdcL2MDUserApi * phost_;
        string exchange_;
    };
    struct md_data_handle_t
    {
        static shared_ptr<utc_time_only_t> new_time(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<utc_time_only_t>(new utc_time_only_t(data.TimeStamp));
        }
        static shared_ptr<qty_t> new_volume(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(data.TotalTradeVolume));
        }
        static shared_ptr<qty_t> new_oi(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(0));
        }
        static shared_ptr<qty_t> new_ask_price1(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(data.OfferPrice1));
        }
        static shared_ptr<qty_t> new_ask_volume1(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(data.OfferVolume1));
        }
        static shared_ptr<qty_t> new_highest_price(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(data.HighPrice));
        }
        static shared_ptr<qty_t> new_lowest_price(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(data.LowPrice));
        }
        static shared_ptr<qty_t> new_upper_limit(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(0.0));
        }
        static shared_ptr<qty_t> new_lower_limit(const CSecurityFtdcL2MarketDataField & data)
        {
            return shared_ptr<qty_t>(new qty_t(0.0));
        }
    };
    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        CSecurityFtdcUserLoginField,
        CSecurityFtdcUserLoginField,
        CSecurityFtdcSpecificInstrumentField,
        CSecurityFtdcL2MarketDataField,
        CSecurityFtdcRspInfoField,
        md_data_handle_t> _imp_t;

    md_api_t * create_sse_md_api()
    {
        return new md_api_t("SSE");
    }
    md_api_t * create_sze_md_api()
    {
        return new md_api_t("SZE");
    }
}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
    exchange_imp_t(
        const string & ip,
        const string & broker,
        const string & user,
        const string & password,
        shared_ptr<logger_t> logger,
        const string & location,
        const size_t & threads)
        : _imp_t(
        ip, broker, user, password, logger, threads,
        location == "SZE" ? create_sze_md_api : create_sse_md_api)
    {
    }
    using _imp_t::send;
};
void md_exchange_t::send(shared_ptr<message_i> req, shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(
    const string & ip,
    const string & broker,
    const string & user,
    const string & password,
    shared_ptr<logger_t> logger,
    const string & location,
    const size_t & threads) :
    impl_(new exchange_imp_t(ip, broker, user, password, logger, location, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}