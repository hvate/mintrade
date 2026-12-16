/*
 * Fake market data adapter for unit tests.
 */

#include "md_fake.h"

#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include "os/string_s.h"     // strcpy_s

using namespace std;
using namespace fake;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::market_data_t;

namespace
{
    struct md_data_field_t
    {
        char ActionDay[20];
        char TradingDay[8];
        char UpdateTime[20];
        uint16_t UpdateMillisec;
        char InstrumentID[20];
        double LastPrice;
        int64_t Volume;
        double Turnover;
        int64_t OpenInterest;
        double BidPrice1;
        int64_t BidVolume1;
        double AskPrice1;
        int64_t AskVolume1;
        double UpperLimitPrice;
        double LowerLimitPrice;
        double OpenPrice;
        double HighestPrice;
        double LowestPrice;
    };

    struct md_instr_field_t
    {
        char* InstrumentID;
    };

    struct md_rsp_field_t
    {
        int ErrorID;
        char ErrorMsg[20];
    };

    struct md_loginreq_field_t
    {
        char BrokerID[20];
        char UserID[20];
        char Password[20];
    };

    struct md_loginrsp_field_t
    {
    };

    class md_spi_t
    {
        public:
            virtual ~md_spi_t()
            {
            }
            virtual void OnRtnDepthMarketData(
                    md_data_field_t* pDepthMarketData) = 0;
            virtual void OnRspSubMarketData(
                    md_instr_field_t* pSpecificInstrument,
                    md_rsp_field_t* pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int nReason) = 0;
            virtual void OnRspUserLogin(
                    md_loginrsp_field_t* pRspUserLogin,
                    md_rsp_field_t* pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void on_uns(char* ppInstrumentID[], int nCount) = 0;
    };

    class md_api_t
    {
        public:
            ~md_api_t()
            {
            }

            int SubscribeMarketData(char* ppInstrumentID[], int nCount)
            {
                for (int i = 0; i < nCount; ++i)
                {
                    md_instr_field_t instr{ppInstrumentID[i]};
                    md_rsp_field_t rsp{};
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
                return 0;
            }

            int UnSubscribeMarketData(char* ppInstrumentID[], int nCount)
            {
                spi_->on_uns(ppInstrumentID, nCount);
                return 0;
            }

            void Release()
            {
                delete this;
            }

            void Init()
            {
                md_loginrsp_field_t rsp_login{};
                md_rsp_field_t rsp{};
                spi_->OnRspUserLogin(&rsp_login, &rsp, 0, true);
            }

            void RegisterFront(char*)
            {
            }

            void RegisterSpi(md_spi_t* pSpi)
            {
                spi_ = pSpi;
            }

            int ReqUserLogin(md_loginreq_field_t*, int)
            {
                return 0;
            }

        private:
            md_spi_t* spi_;
    };

    typedef md_exchange_imp_t<
        md_api_t,
        md_spi_t,
        md_loginreq_field_t,
        md_loginrsp_field_t,
        md_instr_field_t,
        md_data_field_t,
        md_rsp_field_t,
        to_ex_market_data_t<md_data_field_t>> _imp_t;
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
    	exchange_imp_t()
       : _imp_t(
                    "", "", "", "", 2,
                    vector<uint32_t>{}, vector<uint32_t>{},
                    [](){return new md_api_t;})
    	{
    	}

        using _imp_t::send;
        void on_data(const market_data_t& md)
        {
            md_data_field_t data{};
            strcpy_s(data.InstrumentID, md.contract().c_str());
            auto time_str = string(calendar_time_t::from_nano_since_epoch(
                        md.timestamps().exchange()));
            auto date = time_str.substr(0,8);
            auto time = time_str.substr(9);
            strcpy_s(data.ActionDay, date.c_str());
            auto trade_day = md.tradingday().empty() ? date : md.tradingday();
            strcpy_s(data.TradingDay, trade_day.c_str());
            strcpy_s(data.UpdateTime, time.c_str());
            data.LastPrice = md.lastprice();
            data.Volume = md.volume();
            data.Turnover = md.turnover();
            data.OpenInterest = md.openinterest();
            data.BidPrice1 = md.bid(0).price();
            data.BidVolume1 = md.bid(0).volume();
            data.AskPrice1 = md.ask(0).price();
            data.AskVolume1 = md.ask(0).volume();
            data.UpperLimitPrice = md.max_price();
            data.LowerLimitPrice = md.min_price();
            OnRtnDepthMarketData(&data);
        }

        void on_uns(char* ppInstrumentID[], int nCount) override
        {
            uns_instrs_.assign(ppInstrumentID, ppInstrumentID + nCount);
        }

        std::vector<string> get_uns()
        {
            return uns_instrs_;
        }
    private:
        std::vector<string> uns_instrs_;
};

void md_exchange_t::send(msg_t& req, shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t():
	impl_(new exchange_imp_t)
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::on_data(const market_data_t& md)
{
    impl_->on_data(md);
}

std::vector<string> md_exchange_t::get_uns()
{
    return impl_->get_uns();
}
