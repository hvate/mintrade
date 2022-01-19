/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "td_exchange_t.h"
#include "SecurityFtdcTraderApi.h"
#include "api_create_func_t.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <string>

using namespace ploutus::exchange::ftdc;
using namespace lts;

namespace
{
    class td_api_t
    {
    public:
        td_api_t(const string & exchange)
            : phost_(CSecurityFtdcTraderApi::CreateFtdcTraderApi()),
            exchange_(exchange),
            plogin_(nullptr),
            reqid_(0)
        {
        }
        ~td_api_t()
        {
            phost_->Release();
        }
        void RegisterSpi(CSecurityFtdcTraderSpi *pSpi)
        {
            phost_->RegisterSpi(pSpi);
        }
        void RegisterFront(char *pszFrontAddress)
        {
            phost_->RegisterFront(pszFrontAddress);
        }
        void Init()
        {
            phost_->Init();
        }
        void Release()
        {
            delete this;
        }
        void SubscribePrivateTopic(SECURITY_TE_RESUME_TYPE nResumeType)
        {
            phost_->SubscribePrivateTopic(nResumeType);
        }
        void SubscribePublicTopic(SECURITY_TE_RESUME_TYPE nResumeType)
        {
            phost_->SubscribePublicTopic(nResumeType);
        }
        int ReqOrderInsert(CSecurityFtdcInputOrderField *pInputOrder, int nRequestID)
        {
            strcpy(pInputOrder->ExchangeID, exchange_.c_str());
            return phost_->ReqOrderInsert(pInputOrder, nRequestID);
        }

        int ReqUserLogin(CSecurityFtdcReqUserLoginField *pReqUserLoginField, int nRequestID)
        {
            CSecurityFtdcAuthRandCodeField auth;
            memset(&auth, 0, sizeof(auth));
            strcpy(auth.RandCode, "");
            plogin_ = pReqUserLoginField;
            reqid_ = nRequestID;
            return phost_->ReqFetchAuthRandCode(&auth, 1);
        }

        int ReqUserLogin2(
            const char * randcode,
            const char * product,
            const char * authcode)
        {
            assert(plogin_);
            strcpy_s(plogin_->RandCode, randcode);
            strcpy_s(plogin_->UserProductInfo, product);
            strcpy_s(plogin_->AuthCode, authcode);
            CSecurityFtdcReqUserLoginField * plogin = plogin_;
            plogin_ = nullptr;
            return phost_->ReqUserLogin(plogin, reqid_);
        }

    private:
        CSecurityFtdcTraderApi * phost_;
        string exchange_;
        CSecurityFtdcReqUserLoginField * plogin_;
        int reqid_;
    };

    struct _const_t
    {
        struct of
        {
            typedef TSecurityFtdcOffsetFlagType type;
            static const type open = SECURITY_FTDC_OF_Open;
            static const type close = SECURITY_FTDC_OF_Close;
            static const type close_today = SECURITY_FTDC_OF_CloseToday;
        };
        struct d
        {
            typedef TSecurityFtdcDirectionType type;
            static const type buy = SECURITY_FTDC_D_Buy;
            static const type sell = SECURITY_FTDC_D_Sell;
        };
        struct ordref
        {
            typedef TSecurityFtdcOrderRefType type;
        };
        struct opt
        {
            typedef TSecurityFtdcOrderPriceTypeType type;
            static const type limit_price = SECURITY_FTDC_OPT_LimitPrice;
        };
        struct hf
        {
            typedef TSecurityFtdcHedgeFlagType type;
            static const type speculation = SECURITY_FTDC_HF_Speculation;
        };
        struct tc
        {
            typedef TSecurityFtdcTimeConditionType type;
            static const type gfd = SECURITY_FTDC_TC_GFD;
        };
        struct tert
        {
            typedef SECURITY_TE_RESUME_TYPE type;
            static const type resume = SECURITY_TERT_RESUME;
            static const type restart = SECURITY_TERT_RESTART;
            static const type quick = SECURITY_TERT_QUICK;
        };
        struct vc
        {
            typedef TSecurityFtdcVolumeConditionType type;
            static const type av = SECURITY_FTDC_VC_AV;
        };
        struct price
        {
            typedef TSecurityFtdcStockPriceType type;
            static void dbl2ftdc(const double & src, type & dst)
            {
                strcpy(dst, std::to_string(src).c_str());
                assert(std::to_string(src).size() < sizeof(dst));
            }
            static void ftdc2dbl(const type & src, double & dst)
            {
                dst = std::stod(src);
            }
        };
        struct vol
        {
            typedef TSecurityFtdcVolumeType type;
        };
        struct cc
        {
            typedef TSecurityFtdcContingentConditionType type;
            static const type immediately = SECURITY_FTDC_CC_Immediately;
        };
        struct fcc
        {
            typedef TSecurityFtdcForceCloseReasonType type;
            static const type not_force_close = SECURITY_FTDC_FCC_NotForceClose;
        };
    };
    typedef td_exchange_imp_t<
        td_api_t,
        CSecurityFtdcTraderSpi,
        CSecurityFtdcReqUserLoginField,
        CSecurityFtdcRspUserLoginField,
        CSecurityFtdcInputOrderField,
        CSecurityFtdcTradeField,
        CSecurityFtdcRspInfoField,
        _const_t> _imp_t;
}

class td_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(
		const string & ip,
		const string & broker,
		const string & user,
		const string & password,
        const string & product,
        const string & auth,
        const string & location,
        shared_ptr<logger_t> logger,
        const size_t & threads)
        : exchange_imp_t(
        ip, broker, user, password, product, auth, logger, threads,
        api_create_func_t<td_api_t>::select(location)())
	{
	}
    using _imp_t::send;
    using _imp_t::run;
private:
	exchange_imp_t(
		const string & ip,
		const string & broker,
		const string & user,
		const string & password,
        const string & product,
        const string & auth,
        shared_ptr<logger_t> logger,
        const size_t & threads,
        td_api_t * phost)
        : _imp_t(ip, broker, user, password, logger, threads, phost, false),
        logger_(logger),
        phost_(phost),
        product_(product),
        auth_(auth)
	{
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
                "Rand and Auth Failed:",
                "Error Code -", pRspInfo->ErrorID,
                "Error Message -", pRspInfo->ErrorMsg);
        }
        phost_->ReqUserLogin2(
            pAuthRandCode->RandCode,
            product_.c_str(),
            auth_.c_str());
    }

private:
    shared_ptr<logger_t> logger_;
    td_api_t * phost_;
    const string product_;
    const string auth_;
};

void td_exchange_t::send(shared_ptr<message_i> req, shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(
	const string & ip,
	const string & broker,
	const string & user,
	const string & password,
    const string & product,
    const string & auth,
    const string & location,
    shared_ptr<logger_t> logger,
    const size_t & threads):
	impl_(new exchange_imp_t(
        ip, broker, user, password, product, auth, location, logger, threads))
{
    impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}
