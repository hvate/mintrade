/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_sim_i 实现 — SUB_SYM/UNS_SYM 订阅与 per-contract 成交统计汇总。
 *
 * subscribe 以 shared_from_this 作 receptor 收 PUB_MKT；get_* 遍历 map 求和。
 * 详见 td_sim_i.h 与 exchange/README.md §td_sim_i。
 */
#include <numeric>
#include "td_sim_i.h"
#include "protobuf/subscription_t.pb.h"

using namespace ploutus::exchange;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_t;

td_sim_i::td_sim_i(std::shared_ptr<sender_i> md_server)
  : md_server_(md_server)
{
}

td_sim_i::~td_sim_i()
{
}

// 构造 SUB_SYM 并 send 至 md_server_；is_local=true 表示仿真本地行情。
void td_sim_i::subscribe(const std::string& symbol)
{
    subscription_t sub_mkt;
    sub_mkt.set_name(symbol);
    sub_mkt.set_is_local(true);
    msg_t mkt_msg = { msg_t::SUB_SYM, &sub_mkt };
    auto ss = md_server_.lock();
    if (!ss)
        return;
    ss->send(mkt_msg, shared_from_this());
}

// 构造 UNS_SYM 退订全部仿真行情订阅。
void td_sim_i::unsubscribe()
{
    unsubscription_t uns;
    msg_t msg = { msg_t::UNS_SYM, &uns };
    auto ss = md_server_.lock();
    if (!ss)
        return;
    ss->send(msg, shared_from_this());
}

// 按 contract 将 rejected/filled/cancel 四类统计 entry 置零。
void td_sim_i::reset_stat(const std::string& contract)
{
    rejected_order_[contract] = 0;
    filled_order_[contract] = 0;
    cancel_qty_[contract] = 0;
    filled_qty_[contract] = 0;
}

// 遍历 rejected_order_ 求各合约 entry 之和。
int64_t td_sim_i::get_rejected_order()
{
    auto ret = std::accumulate(
        rejected_order_.begin(),
        rejected_order_.end(),
        int64_t{0},
        [](int64_t sum, const auto& pair) {
            const auto& [key, value] = pair;
            return sum + value;
        }
    );
    return ret;
}

// 遍历 filled_order_ 求各合约完全成交单数之和。
int64_t td_sim_i::get_filled_order()
{
    int64_t ret = 0;
    for (const auto& it : filled_order_)
    {
        ret += it.second;
    }
    return ret;
}

// 遍历 cancel_qty_ 求各合约累计撤单量之和。
int64_t td_sim_i::get_cancel_qty()
{
    int64_t ret = 0;
    for (const auto& it : cancel_qty_)
    {
        ret += it.second;
    }
    return ret;
}

// 遍历 filled_qty_ 求各合约累计成交量之和。
int64_t td_sim_i::get_filled_qty()
{
    int64_t ret = 0;
    for (const auto& it : filled_qty_)
    {
        ret += it.second;
    }
    return ret;
}

