/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_exchange_t.h"
#include "SecurityFtdcMdApi.h"
#include "api_create_func_t.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/time/clock_time_t.h>
#include <string>

using namespace lts;
using namespace ploutus::exchange::ftdc;
using ploutus::time::clock_time_t;

namespace
{
    class md_api_t
    {
    public:
        md_api_t(const string & exchange)
            : phost_(CSecurityFtdcMdApi::CreateFtdcMdApi()),
            exchange_(exchange)
        {
        }
        ~md_api_t()
        {
            phost_->Release();
        }
        int SubscribeMarketData(char *ppInstrumentID[], int nCount)
        {
            return phost_->SubscribeMarketData(ppInstrumentID, nCount, &exchange_[0]);
        }

        int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
        {
            return phost_->UnSubscribeMarketData(ppInstrumentID, nCount, &exchange_[0]);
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
        void RegisterSpi(CSecurityFtdcMdSpi *pSpi)
        {
            phost_->RegisterSpi(pSpi);
        }
        int ReqUserLogin(CSecurityFtdcReqUserLoginField *pReqUserLoginField, int nRequestID)
        {
            return phost_->ReqUserLogin(pReqUserLoginField, nRequestID);
        }
    private:
        CSecurityFtdcMdApi * phost_;
        string exchange_;
    };
    typedef md_exchange_imp_t<
        md_api_t,
        CSecurityFtdcMdSpi,
        CSecurityFtdcReqUserLoginField,
        CSecurityFtdcRspUserLoginField,
        CSecurityFtdcSpecificInstrumentField,
        CSecurityFtdcDepthMarketDataField,
        CSecurityFtdcRspInfoField> _imp_t;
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
        api_create_func_t<md_api_t>::select(location))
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