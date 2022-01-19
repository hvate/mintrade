/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_exchange_t.h"
#include "UDP_RECV_SH.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <string>
#include <thread>
#include <atomic>
#include <cassert>

using namespace htjs;
using namespace ploutus::exchange::ftdc;

using ploutus::protobuf::msg_t;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct md_day_traits<SHFEQuotDataT>
            {
                static std::string to_trade_day(const SHFEQuotDataT & data)
                {
                    return std::string(data.ActionDay, data.ActionDay+8);
                }
            };
        }
    }
}

namespace
{
    struct _login_t
    {
        char BrokerID[128];
        char UserID[128];
        char Password[128];
    };

    struct _instr_field_t
    {
        char * InstrumentID;
    };

    struct _rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    class _spi_i
    {
        public:
            virtual void OnRspSubMarketData(
                    _instr_field_t *pSpecificInstrument,
                    _rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnRtnDepthMarketData(
                    SHFEQuotDataT *pDepthMarketData) = 0;

            virtual void OnFrontConnected() = 0;

            virtual void OnRspUserLogin(
                    _login_t *pRspUserLogin,
                    _rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
    };

    class _api_t
    {
        public:
            _api_t()
            {
                assert(_spi == nullptr);
            }

            ~_api_t()
            {
                _dead = true;
                thread_->join();
            }

            static _api_t * CreateFtdcMdApi()
            {
                return new _api_t;
            }

            void RegisterSpi(_spi_i * spi)
            {
                _spi = spi;
            }

            void RegisterFront(char * ip)
            {
                thread_.reset(new std::thread(_subscribe, ip, _callback));
            }

            void ReqUserLogin(_login_t * login, int)
            {
                _rsp_info_t rsp = {};
                _spi->OnRspUserLogin(login, &rsp, 0, true);
            }

            void Init()
            {
            }

            void Release()
            {
                delete this;
            }

            void SubscribeMarketData(char ** instrs, size_t size)
            {
                _rsp_info_t rsp = {};
                _instr_field_t instr = {};
                for (size_t i = 0; i < size; ++i)
                {
                    instr.InstrumentID = instrs[i];
                    _spi->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
            }

            void UnSubscribeMarketData(char **, size_t)
            {
            }

        private:
            std::shared_ptr<std::thread> thread_;
            static _spi_i * _spi;
            static std::atomic<bool> _dead;
            static void _subscribe(const char * ip, MCSubscribeCallback cb)
            {
                try
                {
                    MCSubscribe(ip, cb);
                }
                catch(...)
                {
                }
            }

            static void _callback(SHFEQuotDataT * data)
            {
                if(_dead)
                {
                    throw 0;
                }
                static bool _first = true;
                if (_first)
                {
                    _spi->OnFrontConnected();
                    _first = false;
                    return;
                }
                _spi->OnRtnDepthMarketData(data);
            }
    };
    _spi_i * _api_t::_spi = nullptr;
    std::atomic<bool> _api_t::_dead{false};

    typedef md_exchange_imp_t<
        _api_t,
        _spi_i,
        _login_t,
        _login_t,
        _instr_field_t,
        SHFEQuotDataT,
        _rsp_info_t> _imp_t;
}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(const std::string & ip, const size_t & threads)
        : _imp_t(ip, "", "", "", threads)
	{
	}

    using _imp_t::send;
};

void md_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string & ip, const size_t & threads)
    : impl_(new exchange_imp_t(ip, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
