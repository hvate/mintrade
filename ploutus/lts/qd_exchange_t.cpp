/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "qd_exchange_t.h"
#include "SecurityFtdcQueryApi.h"
#include <string>
#include <mutex>
#include <condition_variable>
#include <map>

using namespace lts;
using std::string;
using std::shared_ptr;
using std::unique_ptr;
using std::once_flag;
using std::call_once;
using std::unique_lock;
using std::mutex;
using std::map;
using std::condition_variable;
using ploutus::log::logger_t;

class qd_exchange_t::qd_imp_t final: public CSecurityFtdcQuerySpi
{
public:
    qd_imp_t(
        const string & ip,
        const string & broker,
        const string & user,
        const string & password,
        const string & product,
        const string & auth,
        shared_ptr<logger_t> logger) :
        phost_(CSecurityFtdcQueryApi::CreateFtdcQueryApi("")),
        logger_(logger)
	{
        strcpy_s(login_.BrokerID, broker.c_str());
        strcpy_s(login_.UserID, user.c_str());
        strcpy_s(login_.Password, password.c_str());
        strcpy_s(login_.UserProductInfo, product.c_str());
        strcpy_s(login_.AuthCode, auth.c_str());
        phost_->RegisterSpi(this);
        logger_->info("Connect to QD server:", ip.c_str());
        phost_->RegisterFront(const_cast<char *>(&ip[0]));
        phost_->Init();
        unique_lock<mutex> lock(mutex_);
        cv_.wait(lock);
	}
    ~qd_imp_t()
    {
        phost_->Release();
    }
private:
    virtual void OnFrontConnected() override final
    {
        CSecurityFtdcAuthRandCodeField pAuthRandCode;
        memset(&pAuthRandCode, 0, sizeof(pAuthRandCode));
        strcpy(pAuthRandCode.RandCode, "");
        phost_->ReqFetchAuthRandCode(&pAuthRandCode, 1);
    }
    virtual void OnRspFetchAuthRandCode(
        CSecurityFtdcAuthRandCodeField *pAuthRandCode,
        CSecurityFtdcRspInfoField *pRspInfo,
        int nRequestID,
        bool bIsLast) override final
    {
        if (pRspInfo->ErrorID != 0)
        {
            logger_->erro(
                "QD Rand and Auth Failed:",
                "Error Code -", pRspInfo->ErrorID,
                "Error Message -", pRspInfo->ErrorMsg);
        }
        strcpy_s(login_.RandCode, pAuthRandCode->RandCode);
        phost_->ReqUserLogin(&login_, 1);
    }
    virtual void OnRspUserLogin(
        CSecurityFtdcRspUserLoginField *pRspUserLogin,
        CSecurityFtdcRspInfoField *pRspInfo,
        int nRequestID,
        bool bIsLast) override final
    {
        unique_lock<mutex> lock(mutex_);
        if (pRspInfo->ErrorID == 0)
        {
            logger_->info("QD Loggin succeeds");
        }
        else
        {
            logger_->erro(
                "QD Loggin Failed:",
                "Error Code -", pRspInfo->ErrorID,
                "Error Message -", pRspInfo->ErrorMsg);
        }
        cv_.notify_one();
    }

private:
    shared_ptr<logger_t> logger_;
    CSecurityFtdcQueryApi * phost_;
    CSecurityFtdcReqUserLoginField login_;
    mutex mutex_;
    condition_variable cv_;
};

qd_exchange_t::qd_exchange_t(
	const string & ip,
	const string & broker,
	const string & user,
	const string & password,
    const string & product,
    const string & auth,
    shared_ptr<logger_t> logger):
	impl_(new qd_imp_t(
        ip, broker, user, password, product, auth, logger))
{
}

qd_exchange_t::~qd_exchange_t()
{
}
