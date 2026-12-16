#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
Single-pass factor backtest: MdReplayer -> Ss (live factors) -> Ts -> Strategy.

Use this when you have tick replay files and strategy/signal conf; no pre-built
market_update file required. For offline RegressionFast backtest, run
dump_market_update.py then run_factor_backtest.py instead.
"""

from __future__ import print_function

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()

from ploutus import conf, mkt, prc, log

STRATEGY_NAME = os.environ.get("PLOUTUS_STRATEGY", "regression.smoke")
TRADING_DAY = os.environ.get("PLOUTUS_TRADING_DAY", "20161111")
TICK_FILE = os.environ.get(
    "PLOUTUS_REPLAY_FILE",
    os.path.join(ploutus_env.replay_dir(), "rb%s.new" % TRADING_DAY),
)
PASS_RATE = float(os.environ.get("PLOUTUS_TD_PASS_RATE", "1.0"))


def _ensure_tick():
    if os.path.isfile(TICK_FILE):
        return
    import generate_replay_sample as gen

    gen.CONTRACT = "rb1705"
    gen.TRADINGDAY = TRADING_DAY
    n = int(os.environ.get("PLOUTUS_REPLAY_TICKS", "200"))
    gen.write_replay(TICK_FILE, n, float(os.environ.get("PLOUTUS_REPLAY_BASE_PX", "3200.0")))


def main():
    log.reset("", log.INFO)
    conf.add("risk",     ploutus_env.config_path("risk.conf"))
    conf.add("signal",   ploutus_env.config_path("signals.conf"))
    conf.add("symbol",   ploutus_env.config_path("symbol_list.conf"))
    conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))

    _ensure_tick()

    print("Tick file  :", TICK_FILE)
    print("Trading day:", TRADING_DAY)
    print("Strategy   :", STRATEGY_NAME)

    # 各组件登记到 Engine，结束前按 策略 -> Md -> Ss -> Ts -> Td 关停并 join 后台线程
    engine = mkt.Engine()
    td = engine.add_td(mkt.TdRander(pass_rate=PASS_RATE), "td_rander")
    md = engine.add_md(mkt.MdReplayer([TICK_FILE]), "md_replayer")
    ss = engine.add_ss(mkt.Ss(md, multithread=False))
    ts = engine.add_ts(mkt.Ts(td))
    strat = engine.add_strategy(prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss), STRATEGY_NAME)

    strat.start()
    ticks = md.run(0)
    # 回放在本线程同步推送，Ts 在自己的线程上处理订单：等它处理完，汇总才完整
    ts.wait_idle()
    engine.shutdown()
    strat.show_pnl()
    strat.show_position()
    print("Ticks replayed:", ticks)


if __name__ == "__main__":
    main()
