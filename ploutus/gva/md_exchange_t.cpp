/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#include "md_exchange_t.h"
#include "guava_quote.h"
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include "ploutus/time/calendar_time_t.h"
#include <string>
#include <thread>
#include <atomic>
#include <cassert>
#include <map>

#include "../ploutus/log/logger_t.h"

using namespace gva;
using namespace ploutus::exchange::ftdc;
using ploutus::time::calendar_time_t;

using ploutus::protobuf::msg_t;

using ploutus::log::logger_t;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct md_traits<guava_udp_normal>
            {
                static string to_date(const guava_udp_normal & data)
                {
                    return calendar_time_t::local_time().date_str();
                }
                static string to_time(const guava_udp_normal & data)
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
            struct md_day_traits<guava_udp_normal>
            {
                static std::string to_trade_day(const guava_udp_normal & data)
                {
                    return calendar_time_t::local_time().date_str();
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

    class _spi_i: public guava_quote_event
    {
        public:
            virtual void OnRspSubMarketData(_instr_field_t *pSpecificInstrument, _rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(guava_udp_normal *pDepthMarketData) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(_login_t *pRspUserLogin, _rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;

            virtual void on_receive_nomal(guava_udp_normal * data) final
            {
                /*
                logger_t::verbose("m_seq {} exchange_id {} channel_id {} symbol {} "
                                  "update_time {} millisecond {} quote_flag {} "
                                  "last_px {} total_value {} dd_pos {} "
                                  "bp {} bv {} ap {} av {} ",
                                  data->m_sequence,
                                  (int)(data->m_exchange_id),
                                  (int)(data->m_channel_id),
                                  string(data->InstrumentID, data->InstrumentID+8),
                                  string(data->UpdateTime, data->UpdateTime+9),
                                  data->UpdateMillisec,
                                  (int)(data->m_quote_flag),
                                  data->LastPrice,
                                  data->Volume,
                                  data->Turnover,
                                  data->OpenInterest,
                                  data->BidPrice1,
                                  data->BidVolume1,
                                  data->AskPrice1,
                                  data->AskVolume1);
                */
                OnRtnDepthMarketData(data);
            }
    };

    class _api_t
    {
        public:
            _api_t()
                : need_close_(false)
            {
            }

            ~_api_t()
            {
                if (need_close_)
                {
                    guava_.close();
                }
            }

            static _api_t * CreateFtdcMdApi()
            {
                return new _api_t;
            }

            void RegisterSpi(_spi_i * spi)
            {
                spi_ = spi;
            }

            static void _str2ipport(char * ipstr, std::string & ip, uint16_t & port, const std::string & default_ip, const uint16_t & default_port)
            {
                ip = ipstr;
                if (ip.substr(0, 6) == "udp://")
                {
                    ip = ip.substr(6);
                }
                else
                {
                    ip = default_ip;
                }
                port = default_port;
                auto pos = ip.find(':');
                if (pos != std::string::npos)
                {
                    port = stoi(ip.substr(pos + 1));
                }
                ip = ip.substr(0, pos);
            }

            void RegisterFront(char * addr)
            {
                std::string ip{};
                uint16_t port{};
                _str2ipport(addr, ip, port, "233.54.12.127", 30009); 
                strcpy(cffex_.m_remote_ip, ip.c_str());
                cffex_.m_remote_port = port;
            }

            void ReqUserLogin(_login_t * login, int)
            {
                std::string ip{};
                uint16_t port{};
                _str2ipport(login->UserID, ip, port, "10.1.52.213", 23501); 
                strcpy(cffex_.m_local_ip, ip.c_str());
                cffex_.m_local_port = port;
                guava_.init(cffex_, spi_);
                need_close_ = true;
                static _rsp_info_t rsp = {};
                spi_->OnRspUserLogin(login, &rsp, 0, true);
            }

            void Init()
            {
                spi_->OnFrontConnected();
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
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
            }
            void UnSubscribeMarketData(char **, size_t)
            {
            }

        private:
            _spi_i * spi_;
            guava_quote guava_;
            multicast_info cffex_;
            bool need_close_;
    };

    typedef md_exchange_imp_t<
                  _api_t,
                  _spi_i,
                  _login_t,
                  _login_t,
                  _instr_field_t,
                  guava_udp_normal,
                  _rsp_info_t> _core_t;

    class _imp_t: public _core_t
    {
        private:
            struct instr_comp;
            struct instr_t
            {
                private:
                    typedef char name_t[sizeof(guava_udp_normal::InstrumentID)];

                public:
                    instr_t() = default;
                    instr_t(const name_t & name)
                    {
                        memcpy(name_, name, sizeof(name));
                    }

                private:
                    friend struct instr_comp;
                    name_t name_;
            };

            struct instr_comp
            {
                bool operator()(const instr_t &a, const instr_t &b)
                {
                    return strcmp(a.name_, b.name_) < 0;
                }
            };

        public:
            _imp_t(const std::string & ip, const std::string & user, const size_t & threads)
                : _core_t(ip, "", user, "", threads)
            {
            }

        private:
            static void _copy_time_sale(guava_udp_normal & dst, guava_udp_normal & src)
            {
                dst.LastPrice = src.LastPrice;
                dst.Volume = src.Volume;
                dst.Turnover = src.Turnover;
                dst.OpenInterest = src.OpenInterest;
            }

            static void _copy_lev1(guava_udp_normal & dst, guava_udp_normal & src)
            {
                dst.BidPrice1 = src.BidPrice1;
                dst.BidVolume1 = src.BidVolume1;
                dst.AskPrice1 = src.AskPrice1;
                dst.AskVolume1 = src.AskVolume1;
            }

            virtual void raw_data_process(guava_udp_normal & raw) override
            {
                instr_t instr(raw.InstrumentID);
                auto it = cache_.find(instr);
                if (it == cache_.end() || raw.m_quote_flag == 3)
                {
                    cache_[instr] = raw;
                    return;
                }
                auto & cached = cache_[instr];
                if (raw.m_quote_flag == 0)
                {
                    raw = cached;
                }
                else if (raw.m_quote_flag == 1)
                {
                    _copy_time_sale(cached, raw);
                    _copy_lev1(raw, cached);
                }
                else if (raw.m_quote_flag == 2)
                {
                    _copy_time_sale(raw, cached);
                    _copy_lev1(cached, raw);
                }
                else
                {
                    assert(false);
                }
            }

        private:
            std::map<instr_t, guava_udp_normal, instr_comp> cache_;
    };
}

class md_exchange_t::exchange_imp_t : private _imp_t
{
public:
	exchange_imp_t(const std::string & ip, const std::string & user, const size_t & threads)
        : _imp_t(ip, user, threads)
	{
	}

    using _imp_t::send;
};

void md_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

md_exchange_t::md_exchange_t(const std::string & ip, const std::string & user, const size_t & threads)
    : impl_(new exchange_imp_t(ip, user, threads))
{
}

md_exchange_t::~md_exchange_t()
{
}
