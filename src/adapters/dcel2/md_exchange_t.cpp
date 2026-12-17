/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 把大商所 L2（DFITC）的 MdApi 包成 FTDC 行情模板要的 API / SPI，再实例化模板。
 */

#include "MdApi.h"
#include "md_exchange_t.h"
#include "DFITCL2ApiDataType.h"
#include <ploutus/utils/cstr_copy.h>
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>

#include <sstream>

using namespace dcel2;
using namespace DFITC_L2;
using namespace ploutus::exchange::ftdc;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;

namespace
{
    enum DFDataType
    {
        BEST_AND_DEEP = 'A',
        ARBI,
        TEN_ENTRUST,
        REAL_TIME,
        ORDER_STATISTIC,
        MARCH_PRICE                            
    };

    struct L2DFITC_MARKET_DATA
    {
        char InstrumentID[32];
        MDBestAndDeep data;
    };

    struct converL2DFITC
    {
        static std::string to_date(const MDBestAndDeep& data)
        {
            return std::string(data.TradeDate);
        }

        static std::string to_time(const MDBestAndDeep& data)
        {
            return std::string(data.GenTime);
        }

        void operator()(market_data_t& to, const L2DFITC_MARKET_DATA& from, uint64_t nano_since_epoch)
        {
            to.set_contract(from.InstrumentID);
            to.mutable_timestamps()->set_exchange(calendar_time_t(to_date(from.data), to_time(from.data)).nano_since_epoch());
            to.mutable_timestamps()->set_dataserver(nano_since_epoch);
            to.set_lastprice(from.data.LastPrice);
            to.set_volume(from.data.MatchTotQty);
            to.set_turnover(from.data.Turnover);
            to.set_openinterest(from.data.OpenInterest);
            to.set_tradingday(from.data.TradeDate);
            to.set_max_price(from.data.RiseLimit);
            to.set_min_price(from.data.FallLimit);
            if (to.ask_size() > 1) 
                to.clear_ask();

            if (to.bid_size() > 1) 
                to.clear_bid();
            auto bid = to.bid_size() > 0 ? to.mutable_bid(0) : to.add_bid();
            bid->set_price(from.data.BuyPriceOne);
            bid->set_volume(from.data.BuyQtyOne);
            auto bid1 = to.bid_size() > 1 ? to.mutable_bid(1) : to.add_bid();
            bid1->set_price(from.data.BuyPriceTwo);
            bid1->set_volume(from.data.BuyQtyTwo);
            auto bid2 = to.bid_size() > 2 ? to.mutable_bid(2) : to.add_bid();
            bid2->set_price(from.data.BuyPriceThree);
            bid2->set_volume(from.data.BuyQtyThree);
            auto bid3 = to.bid_size() > 3 ? to.mutable_bid(3) : to.add_bid();
            bid3->set_price(from.data.BuyPriceFour);
            bid3->set_volume(from.data.BuyQtyFour);
            auto bid4 = to.bid_size() > 4 ? to.mutable_bid(4) : to.add_bid();
            bid4->set_price(from.data.BuyPriceFive);
            bid4->set_volume(from.data.BuyQtyFive);
            auto ask = to.ask_size() > 0 ? to.mutable_ask(0) : to.add_ask();
            ask->set_price(from.data.SellPriceOne);
            ask->set_volume(from.data.SellQtyOne);
            auto ask1 = to.ask_size() > 1 ? to.mutable_ask(1) : to.add_ask();
            ask1->set_price(from.data.SellPriceTwo);
            ask1->set_volume(from.data.SellQtyTwo);
            auto ask2 = to.ask_size() > 2 ? to.mutable_ask(2) : to.add_ask();
            ask2->set_price(from.data.SellPriceThree);
            ask2->set_volume(from.data.SellQtyThree);
            auto ask3 = to.ask_size() > 3 ? to.mutable_ask(3) : to.add_ask();
            ask3->set_price(from.data.SellPriceFour);
            ask3->set_volume(from.data.SellQtyFour);
            auto ask4 = to.ask_size() > 4 ? to.mutable_ask(4) : to.add_ask();
            ask4->set_price(from.data.SellPriceFive);
            ask4->set_volume(from.data.SellQtyFive);
        }
    };

    struct instr_field_t
    {
        char InstrumentID[32];
    };

    struct login_field_t
    {
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };

    struct loginrsp_field_t
    {
    };

    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    class _api_t;

    class _spi_i
    {
        public:
            _spi_i() {}
            virtual ~_spi_i() {}
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int nReason) = 0;
            virtual void OnRtnDepthMarketData(L2DFITC_MARKET_DATA* pDepthMarketData) = 0;
            virtual void OnRspUserLogin(loginrsp_field_t* pRspUserLogin, rsp_info_t* pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspSubMarketData(instr_field_t* pSpecificInstrument, rsp_info_t* pRspInfo, int nRequestID, bool bIsLast) = 0;
    };

    class _api_t
    {
        public:
            void OnMarketData(void* data)
            {
                char* msg = static_cast<char*>(data);
                if (*msg == BEST_AND_DEEP) 
                {
                    L2DFITC_MARKET_DATA l2Data = {};
                    struct MDBestAndDeep* pMarketData = reinterpret_cast<struct MDBestAndDeep*>(msg+sizeof(char));
                    l2Data.data = *pMarketData;
                    ploutus::utils::copy_cstr(l2Data.InstrumentID, pMarketData->Contract);
                    spi_->OnRtnDepthMarketData(&l2Data);
                }
            }

        public:
            _api_t(const std::string& exchange)
              : exchange_(exchange)
            {
            }

            ~_api_t()
            {
            }

            void Init()
            {
                spi_->OnFrontConnected();
            }

            void RegisterSpi(_spi_i* pspi)
            {
                spi_ = pspi;
            }

            void RegisterFront(char* pszFrontAddress)
            {
                std::string port = "";
                std::string ip = pszFrontAddress;
                if (ip.substr(0, 6) == "udp://") ip = ip.substr(6);

                auto pos = ip.find(':');
                if (pos != std::string::npos) port = ip.substr(pos + 1);

                ip = ip.substr(0, pos);
                udp_addr_ = ip;
                udp_port_ = stoi(port);
            }

            int SubscribeMarketData(char** ppInstrumentID, int nCount)
            {
                for (int i = 0; i < nCount; ++i)
                {
                    instr_field_t instr;
                    ploutus::utils::copy_cstr(instr.InstrumentID, ppInstrumentID[i]);
                    rsp_info_t rsp{};
                    ploutus::utils::copy_cstr(rsp.ErrorMsg, "ok");
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
                return 0;
            }

            int UnSubscribeMarketData(char* ppInstrumentID[], int nCount)
            {
                return 0;
            }

            void Release()
            {
                delete this;
            }

            int ReqUserLogin(login_field_t* pReqUserLoginField, int nRequestID)
            {
                std::string interface = std::string(pReqUserLoginField->BrokerID);
                auto OnDataCb = [this](void* data) { OnMarketData(data); };
                api_f_ = RegisterServer(udp_addr_, udp_port_, interface, OnDataCb);
                rsp_info_t rsp_info{0, "success"};
                loginrsp_field_t login_rsp;
                spi_->OnRspUserLogin(&login_rsp, &rsp_info, 0, true);
                return 0;
            }

        private:
            _spi_i* spi_;
            std::string exchange_;
            std::string udp_addr_;
            int udp_port_;
            std::future<void> api_f_;
    };

    typedef md_exchange_imp_t<
        _api_t,
        _spi_i,
        login_field_t,
        loginrsp_field_t,
        instr_field_t,
        L2DFITC_MARKET_DATA,
        rsp_info_t,
        converL2DFITC> _imp_t;
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& thread) 
          : _imp_t(ip, broker, user, password, thread, std::vector<uint32_t> { }, std::vector<uint32_t> { }, [exchange]() { return new _api_t(exchange); })
        {
        }
        using _imp_t::send;
        using _imp_t::shutdown;
};

md_exchange_t::md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& thread) 
  : impl_(new exchange_imp_t(ip, broker, user, password, exchange, thread))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::shutdown()
{
    impl_->shutdown();
}

void md_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}
