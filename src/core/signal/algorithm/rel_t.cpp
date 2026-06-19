/*
 * 2026 Hvate
 * All rights reserved.
 *
 * rel_t 实现 — 主力与 dep 最新价经 beta 调整后的相对价差。
 */

#include "rel_t.h"
#include "ploutus/protobuf/utils.h"

using ploutus::protobuf::market_data_t;
using namespace ploutus::signal::algorithm;

/** 每 tick：相对价差或 mid 变化率入 datum_（SHIFT keep_extra=1）。 */
void rel_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data;
    data.time = uint64_t(md.timestamps().exchange());

    if (md.contract() == src_contract_)
    {
        data.val = double(md.lastprice())/src_ticksize_;
        src_datum_.add(data);
    }
    else
    {
        data.val = double(md.lastprice())/dep_ticksize_;
        dep_datum_.add(data);
    }
}

/** 窗口首尾 field 比值减 1。 */
double rel_t::get_val()
{
    assert(is_ready());

    //PLOUTUS_LOGI("src back {} src front {} dep back {} dep front {}",
    //               src_datum_.back().val, src_datum_.front().val,
    //               dep_datum_.back().val, dep_datum_.front().val);
    if (src_datum_.empty() || dep_datum_.empty())
    {
        return NAN;
    }
    else
    {
        return pwr_((src_datum_.back().val - src_datum_.front().val) - beta_ * (dep_datum_.back().val - dep_datum_.front().val));
    }
}

rel_t::rel_t(std::string src_contract, double beta, uint64_t seconds, pwr_func_t pwr, double src_ticksize, double dep_ticksize)
    : src_contract_(src_contract),
      beta_(beta),
      src_datum_(seconds, 1),
      dep_datum_(seconds, 1),
      pwr_(pwr),
      src_ticksize_(src_ticksize),
      dep_ticksize_(dep_ticksize)
{
}

