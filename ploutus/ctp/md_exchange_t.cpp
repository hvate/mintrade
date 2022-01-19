/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_exchange_t.h"
#include "ThostFtdcMdApi.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <string>

using namespace ctp;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct to_l5_market_data_t<CThostFtdcDepthMarketDataField> 
                    : public to_ex_market_data_t<CThostFtdcDepthMarketDataField>
            {
                void operator() (
                        market_data_t &to,
                        const CThostFtdcDepthMarketDataField &from,
                        uint64_t nano_since_epoch)
                {
                    to_ex_market_data_t<CThostFtdcDepthMarketDataField>::operator()(to, from, nano_since_epoch);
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
                    /*
                    logger_t::info(
                            "inst: {},\n"
                            "bid1: {},\n"
                            "ask1: {},\n"
                            "bid2: {},\n"
                            "ask2: {},\n"
                            "bid3: {},\n"
                            "ask3: {},\n"
                            "bid4: {},\n"
                            "ask4: {}\n",
                            "bid5: {},\n"
                            "ask5: {},\n"
                            "day: {},\n"
                            "time: {},\n"
                            "mili: {}\n",
                            from.InstrumentID,
                            from.BidPrice1,
                            from.AskPrice1,
                            from.BidPrice2,
                            from.AskPrice2,
                            from.BidPrice3,
                            from.AskPrice3,
                            from.BidPrice4,
                            from.AskPrice4,
                            from.BidPrice5,
                            from.AskPrice5,
                            from.TradingDay,
                            from.UpdateTime,
                            from.UpdateMillisec);
                    */
                }
            };
        }
    }
}

namespace
{
    typedef md_exchange_imp_t<
        CThostFtdcMdApi,
        CThostFtdcMdSpi,
        CThostFtdcReqUserLoginField,
        CThostFtdcRspUserLoginField,
        CThostFtdcSpecificInstrumentField,
        CThostFtdcDepthMarketDataField,
        CThostFtdcRspInfoField,
        to_l5_market_data_t<CThostFtdcDepthMarketDataField>> _imp_t;
}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(const std::string & ip, const std::string & broker, const std::string & user, const std::string & password, const size_t & threads)
        : _imp_t(ip, broker, user, password, threads)
	{
	}

    using _imp_t::send;
};

void md_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string & ip, const std::string & broker, const std::string & user, const std::string & password, const size_t & threads)
    : impl_(new exchange_imp_t(ip, broker, user, password, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
