/*
 * 2026 Hvate
 * All rights reserved.
 *
 * 单测用的空实现 CThostFtdcTraderApi：每个纯虚函数什么都不做（int 返回 0）。
 * 由 scripts/gen-ctp-stub-trader-api.py 根据 src/adapters/ctp/v6.3.15/include/ThostFtdcTraderApi.h 生成，不要手改；
 * 升级 CTP SDK 后重新生成。
 */
#ifndef __CTP_STUB_TRADER_API_H__
#define __CTP_STUB_TRADER_API_H__

#include "ThostFtdcTraderApi.h"

namespace ctp_test
{
    class stub_trader_api_t : public CThostFtdcTraderApi
    {
        public:
            void Release() override {}
            void Init() override {}
            int Join() override { return 0; }
            const char* GetTradingDay() override { return ""; }
            void RegisterFront(char* pszFrontAddress) override {}
            void RegisterNameServer(char* pszNsAddress) override {}
            void RegisterFensUserInfo(CThostFtdcFensUserInfoField* pFensUserInfo) override {}
            void RegisterSpi(CThostFtdcTraderSpi* pSpi) override {}
            void SubscribePrivateTopic(THOST_TE_RESUME_TYPE nResumeType) override {}
            void SubscribePublicTopic(THOST_TE_RESUME_TYPE nResumeType) override {}
            int ReqAuthenticate(CThostFtdcReqAuthenticateField* pReqAuthenticateField, int nRequestID) override { return 0; }
            int RegisterUserSystemInfo(CThostFtdcUserSystemInfoField* pUserSystemInfo) override { return 0; }
            int SubmitUserSystemInfo(CThostFtdcUserSystemInfoField* pUserSystemInfo) override { return 0; }
            int ReqUserLogin(CThostFtdcReqUserLoginField* pReqUserLoginField, int nRequestID) override { return 0; }
            int ReqUserLogout(CThostFtdcUserLogoutField* pUserLogout, int nRequestID) override { return 0; }
            int ReqUserPasswordUpdate(CThostFtdcUserPasswordUpdateField* pUserPasswordUpdate, int nRequestID) override { return 0; }
            int ReqTradingAccountPasswordUpdate(CThostFtdcTradingAccountPasswordUpdateField* pTradingAccountPasswordUpdate, int nRequestID) override { return 0; }
            int ReqUserAuthMethod(CThostFtdcReqUserAuthMethodField* pReqUserAuthMethod, int nRequestID) override { return 0; }
            int ReqGenUserCaptcha(CThostFtdcReqGenUserCaptchaField* pReqGenUserCaptcha, int nRequestID) override { return 0; }
            int ReqGenUserText(CThostFtdcReqGenUserTextField* pReqGenUserText, int nRequestID) override { return 0; }
            int ReqUserLoginWithCaptcha(CThostFtdcReqUserLoginWithCaptchaField* pReqUserLoginWithCaptcha, int nRequestID) override { return 0; }
            int ReqUserLoginWithText(CThostFtdcReqUserLoginWithTextField* pReqUserLoginWithText, int nRequestID) override { return 0; }
            int ReqUserLoginWithOTP(CThostFtdcReqUserLoginWithOTPField* pReqUserLoginWithOTP, int nRequestID) override { return 0; }
            int ReqOrderInsert(CThostFtdcInputOrderField* pInputOrder, int nRequestID) override { return 0; }
            int ReqParkedOrderInsert(CThostFtdcParkedOrderField* pParkedOrder, int nRequestID) override { return 0; }
            int ReqParkedOrderAction(CThostFtdcParkedOrderActionField* pParkedOrderAction, int nRequestID) override { return 0; }
            int ReqOrderAction(CThostFtdcInputOrderActionField* pInputOrderAction, int nRequestID) override { return 0; }
            int ReqQueryMaxOrderVolume(CThostFtdcQueryMaxOrderVolumeField* pQueryMaxOrderVolume, int nRequestID) override { return 0; }
            int ReqSettlementInfoConfirm(CThostFtdcSettlementInfoConfirmField* pSettlementInfoConfirm, int nRequestID) override { return 0; }
            int ReqRemoveParkedOrder(CThostFtdcRemoveParkedOrderField* pRemoveParkedOrder, int nRequestID) override { return 0; }
            int ReqRemoveParkedOrderAction(CThostFtdcRemoveParkedOrderActionField* pRemoveParkedOrderAction, int nRequestID) override { return 0; }
            int ReqExecOrderInsert(CThostFtdcInputExecOrderField* pInputExecOrder, int nRequestID) override { return 0; }
            int ReqExecOrderAction(CThostFtdcInputExecOrderActionField* pInputExecOrderAction, int nRequestID) override { return 0; }
            int ReqForQuoteInsert(CThostFtdcInputForQuoteField* pInputForQuote, int nRequestID) override { return 0; }
            int ReqQuoteInsert(CThostFtdcInputQuoteField* pInputQuote, int nRequestID) override { return 0; }
            int ReqQuoteAction(CThostFtdcInputQuoteActionField* pInputQuoteAction, int nRequestID) override { return 0; }
            int ReqBatchOrderAction(CThostFtdcInputBatchOrderActionField* pInputBatchOrderAction, int nRequestID) override { return 0; }
            int ReqOptionSelfCloseInsert(CThostFtdcInputOptionSelfCloseField* pInputOptionSelfClose, int nRequestID) override { return 0; }
            int ReqOptionSelfCloseAction(CThostFtdcInputOptionSelfCloseActionField* pInputOptionSelfCloseAction, int nRequestID) override { return 0; }
            int ReqCombActionInsert(CThostFtdcInputCombActionField* pInputCombAction, int nRequestID) override { return 0; }
            int ReqQryOrder(CThostFtdcQryOrderField* pQryOrder, int nRequestID) override { return 0; }
            int ReqQryTrade(CThostFtdcQryTradeField* pQryTrade, int nRequestID) override { return 0; }
            int ReqQryInvestorPosition(CThostFtdcQryInvestorPositionField* pQryInvestorPosition, int nRequestID) override { return 0; }
            int ReqQryTradingAccount(CThostFtdcQryTradingAccountField* pQryTradingAccount, int nRequestID) override { return 0; }
            int ReqQryInvestor(CThostFtdcQryInvestorField* pQryInvestor, int nRequestID) override { return 0; }
            int ReqQryTradingCode(CThostFtdcQryTradingCodeField* pQryTradingCode, int nRequestID) override { return 0; }
            int ReqQryInstrumentMarginRate(CThostFtdcQryInstrumentMarginRateField* pQryInstrumentMarginRate, int nRequestID) override { return 0; }
            int ReqQryInstrumentCommissionRate(CThostFtdcQryInstrumentCommissionRateField* pQryInstrumentCommissionRate, int nRequestID) override { return 0; }
            int ReqQryExchange(CThostFtdcQryExchangeField* pQryExchange, int nRequestID) override { return 0; }
            int ReqQryProduct(CThostFtdcQryProductField* pQryProduct, int nRequestID) override { return 0; }
            int ReqQryInstrument(CThostFtdcQryInstrumentField* pQryInstrument, int nRequestID) override { return 0; }
            int ReqQryDepthMarketData(CThostFtdcQryDepthMarketDataField* pQryDepthMarketData, int nRequestID) override { return 0; }
            int ReqQrySettlementInfo(CThostFtdcQrySettlementInfoField* pQrySettlementInfo, int nRequestID) override { return 0; }
            int ReqQryTransferBank(CThostFtdcQryTransferBankField* pQryTransferBank, int nRequestID) override { return 0; }
            int ReqQryInvestorPositionDetail(CThostFtdcQryInvestorPositionDetailField* pQryInvestorPositionDetail, int nRequestID) override { return 0; }
            int ReqQryNotice(CThostFtdcQryNoticeField* pQryNotice, int nRequestID) override { return 0; }
            int ReqQrySettlementInfoConfirm(CThostFtdcQrySettlementInfoConfirmField* pQrySettlementInfoConfirm, int nRequestID) override { return 0; }
            int ReqQryInvestorPositionCombineDetail(CThostFtdcQryInvestorPositionCombineDetailField* pQryInvestorPositionCombineDetail, int nRequestID) override { return 0; }
            int ReqQryCFMMCTradingAccountKey(CThostFtdcQryCFMMCTradingAccountKeyField* pQryCFMMCTradingAccountKey, int nRequestID) override { return 0; }
            int ReqQryEWarrantOffset(CThostFtdcQryEWarrantOffsetField* pQryEWarrantOffset, int nRequestID) override { return 0; }
            int ReqQryInvestorProductGroupMargin(CThostFtdcQryInvestorProductGroupMarginField* pQryInvestorProductGroupMargin, int nRequestID) override { return 0; }
            int ReqQryExchangeMarginRate(CThostFtdcQryExchangeMarginRateField* pQryExchangeMarginRate, int nRequestID) override { return 0; }
            int ReqQryExchangeMarginRateAdjust(CThostFtdcQryExchangeMarginRateAdjustField* pQryExchangeMarginRateAdjust, int nRequestID) override { return 0; }
            int ReqQryExchangeRate(CThostFtdcQryExchangeRateField* pQryExchangeRate, int nRequestID) override { return 0; }
            int ReqQrySecAgentACIDMap(CThostFtdcQrySecAgentACIDMapField* pQrySecAgentACIDMap, int nRequestID) override { return 0; }
            int ReqQryProductExchRate(CThostFtdcQryProductExchRateField* pQryProductExchRate, int nRequestID) override { return 0; }
            int ReqQryProductGroup(CThostFtdcQryProductGroupField* pQryProductGroup, int nRequestID) override { return 0; }
            int ReqQryMMInstrumentCommissionRate(CThostFtdcQryMMInstrumentCommissionRateField* pQryMMInstrumentCommissionRate, int nRequestID) override { return 0; }
            int ReqQryMMOptionInstrCommRate(CThostFtdcQryMMOptionInstrCommRateField* pQryMMOptionInstrCommRate, int nRequestID) override { return 0; }
            int ReqQryInstrumentOrderCommRate(CThostFtdcQryInstrumentOrderCommRateField* pQryInstrumentOrderCommRate, int nRequestID) override { return 0; }
            int ReqQrySecAgentTradingAccount(CThostFtdcQryTradingAccountField* pQryTradingAccount, int nRequestID) override { return 0; }
            int ReqQrySecAgentCheckMode(CThostFtdcQrySecAgentCheckModeField* pQrySecAgentCheckMode, int nRequestID) override { return 0; }
            int ReqQrySecAgentTradeInfo(CThostFtdcQrySecAgentTradeInfoField* pQrySecAgentTradeInfo, int nRequestID) override { return 0; }
            int ReqQryOptionInstrTradeCost(CThostFtdcQryOptionInstrTradeCostField* pQryOptionInstrTradeCost, int nRequestID) override { return 0; }
            int ReqQryOptionInstrCommRate(CThostFtdcQryOptionInstrCommRateField* pQryOptionInstrCommRate, int nRequestID) override { return 0; }
            int ReqQryExecOrder(CThostFtdcQryExecOrderField* pQryExecOrder, int nRequestID) override { return 0; }
            int ReqQryForQuote(CThostFtdcQryForQuoteField* pQryForQuote, int nRequestID) override { return 0; }
            int ReqQryQuote(CThostFtdcQryQuoteField* pQryQuote, int nRequestID) override { return 0; }
            int ReqQryOptionSelfClose(CThostFtdcQryOptionSelfCloseField* pQryOptionSelfClose, int nRequestID) override { return 0; }
            int ReqQryInvestUnit(CThostFtdcQryInvestUnitField* pQryInvestUnit, int nRequestID) override { return 0; }
            int ReqQryCombInstrumentGuard(CThostFtdcQryCombInstrumentGuardField* pQryCombInstrumentGuard, int nRequestID) override { return 0; }
            int ReqQryCombAction(CThostFtdcQryCombActionField* pQryCombAction, int nRequestID) override { return 0; }
            int ReqQryTransferSerial(CThostFtdcQryTransferSerialField* pQryTransferSerial, int nRequestID) override { return 0; }
            int ReqQryAccountregister(CThostFtdcQryAccountregisterField* pQryAccountregister, int nRequestID) override { return 0; }
            int ReqQryContractBank(CThostFtdcQryContractBankField* pQryContractBank, int nRequestID) override { return 0; }
            int ReqQryParkedOrder(CThostFtdcQryParkedOrderField* pQryParkedOrder, int nRequestID) override { return 0; }
            int ReqQryParkedOrderAction(CThostFtdcQryParkedOrderActionField* pQryParkedOrderAction, int nRequestID) override { return 0; }
            int ReqQryTradingNotice(CThostFtdcQryTradingNoticeField* pQryTradingNotice, int nRequestID) override { return 0; }
            int ReqQryBrokerTradingParams(CThostFtdcQryBrokerTradingParamsField* pQryBrokerTradingParams, int nRequestID) override { return 0; }
            int ReqQryBrokerTradingAlgos(CThostFtdcQryBrokerTradingAlgosField* pQryBrokerTradingAlgos, int nRequestID) override { return 0; }
            int ReqQueryCFMMCTradingAccountToken(CThostFtdcQueryCFMMCTradingAccountTokenField* pQueryCFMMCTradingAccountToken, int nRequestID) override { return 0; }
            int ReqFromBankToFutureByFuture(CThostFtdcReqTransferField* pReqTransfer, int nRequestID) override { return 0; }
            int ReqFromFutureToBankByFuture(CThostFtdcReqTransferField* pReqTransfer, int nRequestID) override { return 0; }
            int ReqQueryBankAccountMoneyByFuture(CThostFtdcReqQueryAccountField* pReqQueryAccount, int nRequestID) override { return 0; }
    };
}

#endif
