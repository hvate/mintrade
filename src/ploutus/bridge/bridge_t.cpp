/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */


#include "bridge_t.h"
#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/log/logger_t.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/exchange/td_sim_i.h"
#include "src/ploutus/trade/trade_server_t.h"


using namespace ploutus::bridge;
using ploutus::exchange::td_sim_i;
using ploutus::trade::trade_server_t;

bridge_t::bridge_t(std::shared_ptr<ploutus::exchange::td_sim_i> td)
    : td_(td)
{
}

double bridge_t::get_total_pnl()
{
    double pnl = 0.0;
    for (auto s : strats_)
    {
        pnl += s->get_pnl();
    }
    return pnl;
}

uint64_t bridge_t::get_lastupdate()
{
    uint64_t last = 0L;
    for (auto s : strats_)
    {
        if (s->get_lastupdate() > last)
        {
            last = s->get_lastupdate();
        }
    }
    return last;
}

int bridge_t::get_rejected_order()
{
    return td_->get_rejected_order();
}

int bridge_t::get_filled_order()
{
    return td_->get_filled_order();
}

int bridge_t::get_cancel_qty()
{
    return td_->get_cancel_qty();
}

int bridge_t::get_filled_qty()
{
    return td_->get_filled_qty();
}


