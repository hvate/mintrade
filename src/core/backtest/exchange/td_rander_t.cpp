/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_rander_t 实现 — Ts 压测 / 单遍回放用的合成 Td。
 *
 * 链路：Ts PLC_ORD → send → NEW → ACCEPT → FILLED / CANCEL / 挂着，或 NEW → REJECT；
 *       Md PUB_MKT → recv → 更新买一卖一 → 被穿过的挂单 FILLED。
 * 每单抽一次 u = uniform[0,1)：u < reject_ 拒单；否则 u >= pass_ 撤单；其余放行。seed 非零可复现序列。
 * 放行的单：合约没有行情时按委托价全部成交；有行情时按盘口撮合（见 td_rander_t.h）。
 * 详见 td_rander_t.h 与 exchange/README.md §td_rander_t。
 */

#include "td_rander_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"

using namespace ploutus::exchange;

using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::time::calendar_time_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::order_result_t;

namespace
{
    const char* const k_log_tag = "[td_rander]";

    // seed==0 时用 random_device 生成非零 seed，保证 default_random_engine 合法初始化。
    unsigned int _gen_non_zero_seed(unsigned int seed)
    {
        if (seed > 0) return seed;

        std::random_device rd;
        do
        {
            seed = rd();
        } while(seed == 0);
        PLOUTUS_LOGI("{} random seed={}", k_log_tag, seed);
        return seed;
    }

    // 买 / 卖 volume 手、限价 price 时，盘口这一侧有对手单且价格够得着
    template <typename book_t>
    bool crosses(const book_t& book, int64_t volume, double price)
    {
        if (volume > 0) return book.ask_volume > 0 && price >= book.ask;
        return book.bid_volume > 0 && price <= book.bid;
    }
} // namespace

td_rander_t::td_rander_t(unsigned int seed, double pass, double reject)
  : pass_(pass), reject_(reject), engine_(_gen_non_zero_seed(seed)), dist_(0, 1)
{
}

td_rander_t::~td_rander_t()
{
}

// PLC_ORD：构造 order_result_t → NEW → REJECT，或 NEW → ACCEPT → FILLED / CANCEL / 挂着。
// ABT_ORD：撤挂单。QUE_ORD / PRC_LMT 忽略。
void td_rander_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    if (req.type == msg_t::ABT_ORD)
    {
        cancel_resting(*static_cast<const cancel_order_t*>(req.buf));
        return;
    }

    if (req.type == msg_t::QUE_ORD || req.type == msg_t::PRC_LMT) return;

    assert(req.type == msg_t::PLC_ORD);
    const place_order_t& proto_order = *static_cast<const place_order_t*>(req.buf);

    // 每单只抽一次随机数，拒单、撤单、放行都由这一次决定
    const double draw = dist_(engine_);

    enum class outcome_t { reject, cancel, fill, rest };
    outcome_t outcome = outcome_t::fill;
    double fill_px = proto_order.price();
    uint64_t id = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        id = next_id_nolock();
        if (draw < reject_)
        {
            outcome = outcome_t::reject;
        }
        else if (draw >= pass_)
        {
            outcome = outcome_t::cancel;
        }
        else if (const auto book = books_.find(proto_order.contract()); book != books_.end())
        {
            // 有行情：穿过对手价按对手价成交（市价单只要对手侧有单）；不穿的 GFD 挂着，其余撤掉
            const int64_t volume = proto_order.volume();
            const bool market_ok = proto_order.market_order() && (volume > 0 ? book->second.ask_volume > 0 : book->second.bid_volume > 0);
            if (market_ok || crosses(book->second, volume, proto_order.price()))
            {
                fill_px = volume > 0 ? book->second.ask : book->second.bid;
            }
            else if (proto_order.time_condition() == place_order_t::GFD && !proto_order.market_order())
            {
                outcome = outcome_t::rest;
            }
            else
            {
                outcome = outcome_t::cancel;
            }
        }
    }

    order_result_t result;
    result.set_status(order_result_t::NEW);
    result.set_contract(proto_order.contract());
    result.set_direction(proto_order.direction());
    result.set_logical_id(proto_order.logical_id());
    result.set_remain_volume(proto_order.volume());
    result.set_target_vo(proto_order.volume());
    result.set_cancel_volume(0);
    result.set_filled_volume(0);
    result.set_target_px(proto_order.price());
    result.set_time_condition(proto_order.time_condition());
    result.set_timestamp(id);
    result.set_exchange_id("sim trader");
    result.set_local_id(id);
    result.set_done(false);
    PLOUTUS_LOGD("{} order new local_id={} contract={} volume={} price={}", k_log_tag, id, proto_order.contract(), proto_order.volume(), proto_order.price());

    msg_t rsp = { msg_t::ORD_STS, &result};
    receptor->recv(rsp);

    if (outcome == outcome_t::reject)
    {
        // 柜台拒单：整单作撤，累计量要自洽（成交 0 + 撤单 = 委托量，剩余 0），否则 Ts 账本会拒收
        result.set_status(order_result_t::REJECT);
        result.set_done(true);
        result.set_remain_volume(0);
        result.set_cancel(proto_order.volume());
        result.set_cancel_volume(proto_order.volume());
        receptor->recv(rsp);
        return;
    }

    result.set_status(order_result_t::ACCEPT);
    result.set_exchange_id(std::to_string(result.local_id()));
    receptor->recv(rsp);

    if (outcome == outcome_t::rest)
    {
        // ACCEPT 发出之后才进挂单表：行情线程撮合出的 FILLED 不会跑到 ACCEPT 前面。
        // 这期间到的 tick 不撮合这张单，由下一个 tick 撮合
        PLOUTUS_LOGD("{} order resting local_id={} contract={} volume={} price={}", k_log_tag, id, proto_order.contract(), proto_order.volume(), proto_order.price());
        std::lock_guard<std::mutex> lock(mutex_);
        resting_[id] = resting_t{ result, receptor };
        return;
    }

    if (outcome == outcome_t::fill)
    {
        set_filled(result, fill_px);
    }
    else
    {
        set_cancelled(result);
    }
    receptor->recv(rsp);
}

// PUB_MKT：记下买一卖一，挂单被穿过就按委托价成交；回调在放锁之后、在调用 recv 的（行情）线程上
void td_rander_t::recv(const msg_t& msg)
{
    if (msg.type != msg_t::PUB_MKT || msg.buf == nullptr) return;

    const auto& md = *static_cast<const market_data_t*>(msg.buf);
    std::vector<report_t> reports;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& book = books_[md.contract()];
        book.bid = md.bid_size() > 0 ? md.bid(0).price() : 0.0;
        book.bid_volume = md.bid_size() > 0 ? md.bid(0).volume() : 0;
        book.ask = md.ask_size() > 0 ? md.ask(0).price() : 0.0;
        book.ask_volume = md.ask_size() > 0 ? md.ask(0).volume() : 0;

        for (auto it = resting_.begin(); it != resting_.end(); )
        {
            auto& order = it->second;
            if (order.result.contract() != md.contract() || !crosses(book, order.result.remain_volume(), order.result.target_px()))
            {
                ++it;
                continue;
            }

            PLOUTUS_LOGD("{} order filled local_id={} contract={} volume={} price={} bid={} ask={}", k_log_tag, it->first, md.contract(),
                order.result.remain_volume(), order.result.target_px(), book.bid, book.ask);
            set_filled(order.result, order.result.target_px());
            reports.push_back(report_t{ order.receptor, order.result });
            it = resting_.erase(it);
        }
    }
    deliver(reports);
}

void td_rander_t::watch_market(const std::shared_ptr<sender_i>& md, const std::string& contract)
{
    subscription_t subscription;
    subscription.set_name(contract);
    msg_t msg = { msg_t::SUB_MKT, &subscription };
    PLOUTUS_LOGI("{} watch market contract={}", k_log_tag, contract);
    md->send(msg, shared_from_this());
}

uint64_t td_rander_t::next_id_nolock()
{
    uint64_t id = calendar_time_t::local_time().nano_since_epoch();
    if (id <= last_id_) id = last_id_ + 1;
    last_id_ = id;
    return id;
}

void td_rander_t::cancel_resting(const cancel_order_t& cancel)
{
    std::vector<report_t> reports;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = resting_.find(cancel.local_id());
        if (it == resting_.end())
        {
            // 已成交、已撤或从没挂过：和以前一样不回，Ts 以成交 / 撤单回报为准
            PLOUTUS_LOGD("{} cancel ignored local_id={} reason=not_resting", k_log_tag, cancel.local_id());
            return;
        }

        set_cancelled(it->second.result);
        reports.push_back(report_t{ it->second.receptor, it->second.result });
        resting_.erase(it);
    }
    deliver(reports);
}

void td_rander_t::set_filled(order_result_t& result, double price)
{
    const int64_t volume = result.remain_volume();
    // 一次全部成交，均价就是成交价；策略按 avg_filled_px 记 IOC 成交，CTP 适配器也填它
    result.set_price(price);
    result.set_avg_filled_px(price);
    result.set_volume(volume);
    result.set_filled_volume(volume);
    result.set_status(order_result_t::FILLED);
    result.set_remain_volume(0);
    result.set_done(true);
}

void td_rander_t::set_cancelled(order_result_t& result)
{
    const int64_t volume = result.remain_volume();
    result.set_remain_volume(0);
    result.set_cancel(volume);
    result.set_cancel_volume(volume);
    result.set_status(order_result_t::CANCEL);
    result.set_done(true);
}

void td_rander_t::deliver(std::vector<report_t>& reports)
{
    for (auto& report : reports)
    {
        if (!report.receptor) continue;

        msg_t rsp = { msg_t::ORD_STS, &report.result };
        report.receptor->recv(rsp);
    }
}
