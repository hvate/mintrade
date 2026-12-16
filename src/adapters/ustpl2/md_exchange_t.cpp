/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 把 USTP L2 的 MdApi 包成 FTDC 行情模板要的 API / SPI，再实例化模板（五档映射用 to_l5_market_data_t）。
 */

#include <ploutus/utils/cstr_copy.h>
#include "md_exchange_t.h"

#include <MdApi.h>
#include "UstpApiStruct.h"

#include <ploutus/log/logger_t.h>
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>

#include <assert.h>

using namespace ustpl2;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct md_traits<CUstpFtdcDepthMarketData>
            {
                static std::string to_date(const CUstpFtdcDepthMarketData& data)
                {
                    return calendar_time_t::local_time().date_str();
                }

                static std::string to_time(const CUstpFtdcDepthMarketData& data)
                {
                    std::ostringstream oss;
                    std::string time = sizeof(data.UpdateTime) == 8
                        ? std::string(data.UpdateTime, data.UpdateTime + 8)
                          : std::string(data.UpdateTime);
                    oss << time
                        << '.'
                        << std::setfill('0') << std::setw(3)
                        << static_cast<uint16_t>(data.UpdateMillisec);
                    return oss.str();
                }
            };
            template<>
            struct md_day_traits<CUstpFtdcDepthMarketData>
            {
                static std::string to_trade_day(const CUstpFtdcDepthMarketData& data)
                {
                    return md_traits<CUstpFtdcDepthMarketData>::to_date(data);
                }
            };
            template<>
            struct to_l5_market_data_t<CUstpFtdcDepthMarketData> : public to_ex_market_data_t<CUstpFtdcDepthMarketData>
            {
                void operator() (
                        market_data_t& to,
                        const CUstpFtdcDepthMarketData& from,
                        uint64_t nano_since_epoch) 
                {
                    to_ex_market_data_t<CUstpFtdcDepthMarketData>::operator()(to, from, nano_since_epoch);
                    auto bid2 = to.bid_size() >1 ? to.mutable_bid(1) : to.add_bid();
                    auto ask2 = to.ask_size() >1 ? to.mutable_ask(1) : to.add_ask();
                    bid2->set_price(from.BidPrice2);
                    bid2->set_volume(from.BidVolume2);
                    ask2->set_price(from.AskPrice2);
                    ask2->set_volume(from.AskVolume2);

                    auto bid3 = to.bid_size() >2 ? to.mutable_bid(2) : to.add_bid();
                    auto ask3 = to.ask_size() >2 ? to.mutable_ask(2) : to.add_ask();
                    bid3->set_price(from.BidPrice3);
                    bid3->set_volume(from.BidVolume3);
                    ask3->set_price(from.AskPrice3);
                    ask3->set_volume(from.AskVolume3);

                    auto bid4 = to.bid_size() >3 ? to.mutable_bid(3) : to.add_bid();
                    auto ask4 = to.ask_size() >3 ? to.mutable_ask(3) : to.add_ask();
                    bid4->set_price(from.BidPrice4);
                    bid4->set_volume(from.BidVolume4);
                    ask4->set_price(from.AskPrice4);
                    ask4->set_volume(from.AskVolume4);

                    auto bid5 = to.bid_size() >4 ? to.mutable_bid(4) : to.add_bid();
                    auto ask5 = to.ask_size() >4 ? to.mutable_ask(4) : to.add_ask();
                    bid5->set_price(from.BidPrice5);
                    bid5->set_volume(from.BidVolume5);
                    ask5->set_price(from.AskPrice5);
                    ask5->set_volume(from.AskVolume5);
                }
            };
        }
    }
}

namespace
{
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
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int nReason) = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t* pRspUserLogin,
                    rsp_info_t* pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRspSubMarketData(
                    instr_field_t* pSpecificInstrument,
                    rsp_info_t* pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(CUstpFtdcDepthMarketData* pDepthMarketData) = 0;
            virtual ~_spi_i() {}
    };

    class _api_t
    {
        public:
            void OnMarketData(void* data)
            {
                CUstpFtdcDepthMarketData* msg = static_cast<CUstpFtdcDepthMarketData*>(data);
                spi_->OnRtnDepthMarketData(msg);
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
        CUstpFtdcDepthMarketData,
        rsp_info_t,
        to_l5_market_data_t<CUstpFtdcDepthMarketData>> _imp_t;
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const size_t& thread) 
          : _imp_t(ip, broker, user, password, thread, std::vector<uint32_t> { }, std::vector<uint32_t> { }, [exchange]() {return new _api_t(exchange); })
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
