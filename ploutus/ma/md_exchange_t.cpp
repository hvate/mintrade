/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#include "md_exchange_t.h"
#include "maCliMktData.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <string>
#include <cstring>
#include <atomic>
#include <mutex>
#include <map>

using namespace ma;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;
using std::string;
using std::map;
using std::mutex;
using std::unique_lock;
using std::to_string;

USE_NAMESPACE_MACLI

namespace
{
    struct instrument_t
    {
        char InstrumentID[64];
    };
    struct market_data_t
    {
        char InstrumentID[64];
        double LastPrice;
        int64_t Volume;
        double BidPrice1;
        int64_t BidVolume1;
        double AskPrice1;
        int64_t AskVolume1;
        char TradingDay[9] = {};
        char ActionDay[9] = {};
        char UpdateTime[9] = {};
        uint16_t UpdateMillisec;
    };

    struct login_field_t
    {
        char BrokerID[128];
        char UserID[128];
        char Password[128];
    };

    struct login_rsp_t
    {
    };

    struct rsp_info_t 
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    class md_spi_t;
    class md_api_t
    {
       public:
          md_api_t(const string & location)
             : phost_(new CCliMktDataApi()),
             location_{location},
             req_id_(0)
          {
          }
          ~md_api_t()
          {
             phost_->Exit();
             delete phost_;
          }
          int SubscribeMarketData(char *ppInstrumentID[], int nCount)
          {
              for (int i = 0; i < nCount; ++i)
              {
                  CReqSubMktDataField sub;
                  assert(location_.size() < sizeof(sub.szTopic));
                  assert(strlen(ppInstrumentID[i]) < sizeof(sub.szFilter));
                  strcpy(sub.szTopic, location_.c_str());
                  strcpy(sub.szFilter, ppInstrumentID[i]);
                  auto ret = phost_->SubMktData(&sub);
                  assert(ret == 0);
              }
              return 0;
          }

          int UnSubscribeMarketData(char *ppInstrumentID[], int nCount);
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
              string address(pszFrontAddress);
              auto pos = address.find(':');
              assert(pos != string::npos);
              auto port_str = address.substr(pos + 1);
              address = address.substr(0, pos);
              auto port = atoi(port_str.c_str());
              phost_->RegisterServer(address.c_str(), port);
          }
          void RegisterSpi(md_spi_t *pSpi);
          int ReqUserLogin(login_field_t *, int);
    private:
        CCliMktDataApi * phost_ = nullptr;
        md_spi_t * spi_ = nullptr;
        string location_;
        std::atomic<long> req_id_;
    };

    class md_spi_t : public CCliMktDataSpi
    {
    public:
        void del_sn(const string & contract)
        {
            unique_lock<mutex> lock{mutex_};
            contract2sn_.erase(contract);
        }

        int64_t get_sn(const string & contract) const
        {
            unique_lock<mutex> lock{mutex_};
            auto it = contract2sn_.find(contract);
            if (it != contract2sn_.end())
            {
                return (*it).second;
            }
            return 0;
        }

    public:                
        virtual void OnFrontConnected() = 0;
        virtual void OnRspSubMarketData(instrument_t *pSpecificInstrument, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
        virtual void OnRtnDepthMarketData(market_data_t * pDepthMarketData) = 0;
        virtual void OnRspUserLogin(login_rsp_t *pRspUserLogin, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;

    private:
        virtual int OnConnected(void) override
        {
            OnFrontConnected();
            return 0;
        }

        static void _toGeneralInstrument(const CRspSubMktDataField & specific, instrument_t & general)
        {
            assert(strlen(specific.szFilter) < sizeof(general.InstrumentID));
            strcpy(general.InstrumentID, specific.szFilter);
        }

        virtual int OnRtnSubMktData(CRspSubMktDataField *p_pRspSubTopicField) override
        {
            if (!p_pRspSubTopicField)
            {
                return 0;
            }
            contract2sn_[p_pRspSubTopicField->szFilter] = p_pRspSubTopicField->llAcceptSn;
            instrument_t instrument{};
            rsp_info_t rsp{};
            _toGeneralInstrument(*p_pRspSubTopicField, instrument);
            OnRspSubMarketData(&instrument, &rsp, 0, true);
            return 0;
        }

        static void _toGeneralMarket(const ST_MKT_DATA2 & specific, market_data_t & general)
        {
            static const double PRICE_RATIO = 10000.0;
            assert(strlen(specific.szTrdCode) < sizeof(general.InstrumentID));
            strcpy(general.InstrumentID, specific.szTrdCode);
            general.LastPrice = specific.uiCurPrice / PRICE_RATIO;
            general.Volume = specific.llMatchedVol;
            general.BidPrice1 = specific.uiBidPrice[0] / PRICE_RATIO;
            general.BidVolume1 = specific.llBidVol[0];
            general.AskPrice1 = specific.uiAnsPrice[0] / PRICE_RATIO;
            general.AskVolume1 = specific.llAnsVol[0];

            auto date_num = specific.llMktDataTime / 1000000000;
            auto time_num = specific.llMktDataTime - date_num * 1000000000;
            auto hour_num = time_num / 10000000;
            auto min_num = (time_num % 10000000) / 100000;
            auto sec_num = (time_num % 100000) / 1000;
            auto mili_num = (time_num % 1000);
            assert(date_num < 100000000);
            assert(hour_num < 100);
            assert(min_num < 100);
            assert(sec_num < 100);
            assert(mili_num < 100);
            sprintf(general.TradingDay, "%08d", static_cast<int>(date_num));
            sprintf(general.ActionDay, "%08d", static_cast<int>(date_num));
            sprintf(general.UpdateTime, "%02d:%02d:%02d",
                    static_cast<int>(hour_num),
                    static_cast<int>(min_num),
                    static_cast<int>(sec_num));
            general.UpdateMillisec = mili_num;
        }

        virtual int OnRtnMktData(ST_MKT_DATA2* p_pMktData) override
        {
            market_data_t mkt{};
            _toGeneralMarket(*p_pMktData, mkt);
            OnRtnDepthMarketData(&mkt);
            return 0;
        }

    private:
        map<string, int64_t> contract2sn_;
        mutable mutex mutex_;
    };

    void md_api_t::RegisterSpi(md_spi_t *pSpi)
    {
        spi_ = pSpi;
        phost_->RegisterSpi(pSpi);
    }

    int md_api_t::ReqUserLogin(login_field_t *, int)
    {
        login_rsp_t login_rsp;
        rsp_info_t rsp;
        spi_->OnRspUserLogin(&login_rsp, &rsp, 0, true);
        return 0;
    }

    int md_api_t::UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
    {
        for (int i = 0; i < nCount; ++i)
        {
            if (auto sn = spi_->get_sn(ppInstrumentID[i]))
            {
                spi_->del_sn(ppInstrumentID[i]);
                CReqUnsubMktDataField uns;
                assert(location_.size() < sizeof(uns.szTopic));
                strcpy(uns.szTopic, location_.c_str());
                uns.llAcceptSn = sn;
                auto ret = phost_->UnsubMktData(&uns);
                assert(ret == 0);
            }
        }
        return 0;
    }

    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        login_field_t,
        login_rsp_t,
        instrument_t,
        market_data_t,
        rsp_info_t,
        to_core_market_data_t<market_data_t>> _imp_t;
}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(const std::string & ip, const std::string & broker, const std::string & user, const std::string & password, const std::string & location, const size_t & threads)
        : _imp_t(ip, broker, user, password, threads, {}, {}, [&]() { return new md_api_t(location);})
	{
	}

    using _imp_t::send;
};

void md_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string & ip, const std::string & broker, const std::string & user, const std::string & password, const std::string & location, const size_t & threads)
    : impl_(new exchange_imp_t(ip, broker, user, password, location, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
