/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cacher_t 实现 — ACK_SIG/ACK_MKT 将 protobuf 转为原生结构体，PUB_* 按 seqlock 刷新 value/time 后转发。
 */

#include "cacher_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <algorithm>

using namespace ploutus::signal;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::subscription_result_t;

static const char* const k_log_tag = "[signal_cacher]";

// 把本条 tick 的档位写进 dst，返回写入的档位数。
// 本条比上一条（prev_depth 档）少的档位清回默认值（价 0、量 0），不留上一条的旧盘口。
template<typename level_t, size_t N, typename src_levels_t>
static size_t copy_levels(level_t (&dst)[N], size_t prev_depth, const src_levels_t& src)
{
    const size_t depth = std::min(size_t(src.size()), N);
    for (size_t i = 0; i < depth; ++i)
    {
        dst[i].price = src.Get(int(i)).price();
        dst[i].volume = src.Get(int(i)).volume();
    }

    for (size_t i = depth; i < prev_depth; ++i)
    {
        dst[i].price = 0.0;
        dst[i].volume = 0;
    }
    return depth;
}

cacher_t::cacher_t(const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<pinger_t>& pinger)
  : pinger_(pinger), receptor_(receptor)
{
    signal_.time = 0;
}

cacher_t::~cacher_t()
{
}

void cacher_t::recv(const msg_t& msg)
{
    switch(msg.type)
    {
        case msg_t::ACK_SIG:
        {
            // name / contract / is_accept 只在这里写；策略收到 ACK 之后才会去读
            auto& result = *reinterpret_cast<const subscription_result_t*>(msg.buf);
            signal_.name = result.name();
            if (signal_parser_t::has_port(signal_.name) && symbol_parser_t::has_contract(signal_parser_t::get_port(signal_.name)))
            {
                signal_.contract = symbol_parser_t::get_contract(signal_parser_t::get_port(signal_.name));
            }
            signal_.begin_update();
            signal_.value = NAN;
            signal_.end_update();
            signal_.is_accept = result.is_accept();
            msg_t ack = { msg_t::ACK_SIG, &signal_ };
            if (auto receptor = receptor_.lock()) receptor->recv(ack);
        }
        return;

        case msg_t::PUB_SIG:
        {
            // 一次 PUB_SIG 作为一个版本写入：跨线程读者经 snapshot() 不会读到新值配旧时间戳
            auto& sig = *reinterpret_cast<const protobuf::signal_t*>(msg.buf);
            signal_.begin_update();
            signal_.time = sig.time();
            signal_.value = sig.value();
            signal_.local_time = sig.local_time();
            signal_.end_update();
            pinger_->bingo();
        }
        return;

        default:
            PLOUTUS_LOGW("{} recv unexpected sig msg type {}", k_log_tag, static_cast<int>(msg.type));
            return;
    }
}

md_cacher_t::md_cacher_t(const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<pinger_t>& pinger)
  : pinger_(pinger), receptor_(receptor)
{
    md_.timestamps.exchange = 0;
    md_.timestamps.dataserver = 0;
}

md_cacher_t::~md_cacher_t()
{
}

void md_cacher_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_MKT:
        {
            auto& result = *reinterpret_cast<const subscription_result_t*>(msg.buf);
            md_.contract = result.name();
            md_.is_accept = result.is_accept();
            msg_t ack = { msg_t::ACK_MKT, &md_ };
            if (auto receptor = receptor_.lock()) receptor->recv(ack);
        }
        return;

        case msg_t::PUB_MKT:
        {
            auto& md = *reinterpret_cast<const protobuf::market_data_t*>(msg.buf);
            // 整条 tick 一次写完：跨线程读者经 snapshot() 不会读到新旧混合的盘口
            md_.begin_update();
            md_.volume = md.volume();
            md_.turnover = md.turnover();
            md_.lastprice = md.lastprice();
            md_.openinterest = md.openinterest();
            md_.timestamps.exchange = md.timestamps().exchange();
            md_.timestamps.dataserver = md.timestamps().dataserver();

            bid_depth_ = copy_levels(md_.bid, bid_depth_, md.bid());
            ask_depth_ = copy_levels(md_.ask, ask_depth_, md.ask());

            md_.max_price = md.max_price();
            md_.min_price = md.min_price();
            md_.open_price = md.open_price();
            md_.lowest_price = md.lowest_price();
            md_.highest_price = md.highest_price();
            md_.end_update();

            msg_t ack = { msg_t::PUB_MKT, nullptr };
            if (auto receptor = receptor_.lock()) receptor->recv(ack);

            if (pinger_) pinger_->bingo();
        }
        return;

        case msg_t::AKU_MKT:
        {
            if (auto receptor = receptor_.lock()) receptor->recv(msg);
        }
        return;

        default:
            PLOUTUS_LOGW("{} recv unexpected mkt msg type {}", k_log_tag, static_cast<int>(msg.type));
            return;
    }
}

