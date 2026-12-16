/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_exchange_t — 用 CThostFtdcMdApi 实例化 FTDC 行情模板，五档字段映射见 md_mapping_t.h。
 */

#include "md_exchange_t.h"
#include "md_mapping_t.h"
#include "ThostFtdcMdApi.h"
#include "ploutus/exchange/ftdc/md_exchange_imp_t.h"

using namespace ctp;
using ploutus::protobuf::msg_t;
using namespace ploutus::exchange::ftdc;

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
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const size_t& threads)
          : _imp_t(ip, broker, user, password, threads)
        {
        }

        exchange_imp_t(const std::string& ip,
            const std::string& broker,
            const std::string& user,
            const std::string& password,
            const ploutus::exchange::md_dispatch_options_t& dispatch)
              : _imp_t(ip, broker, user, password, dispatch)
        {
        }

        using _imp_t::send;
        using _imp_t::shutdown;
};

void md_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    return impl_->send(req, receptor);
}

md_exchange_t::md_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const size_t& threads)
  : impl_(new exchange_imp_t(ip, broker, user, password, threads))
{
}

md_exchange_t::md_exchange_t(const std::string& ip,
    const std::string& broker,
    const std::string& user,
    const std::string& password,
    const ploutus::exchange::md_dispatch_options_t& dispatch)
      : impl_(new exchange_imp_t(ip, broker, user, password, dispatch))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::shutdown()
{
    impl_->shutdown();
}
