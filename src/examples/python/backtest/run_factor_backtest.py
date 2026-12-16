#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
Phase 2 — factor-aware bridge backtest via RegressionFast.

Input: *.market_update from dump_market_update.py (length-prefixed market_update_t).
Output: PnL, fill/reject counts, slippage (printed to stdout).

Prerequisite:
  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
"""

from __future__ import print_function

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()

from ploutus.simulator import TdMarket
from ploutus import conf, mkt, backtest, log

STRATEGY_NAME = os.environ.get("PLOUTUS_STRATEGY", "regression.smoke")
TRADING_DAY = os.environ.get("PLOUTUS_TRADING_DAY", "20161111")
TICK_FILE = os.environ.get(
    "PLOUTUS_REPLAY_FILE",
    os.path.join(ploutus_env.replay_dir(), "rb%s.new" % TRADING_DAY),
)
UPDATE_FILE = os.environ.get(
    "PLOUTUS_MARKET_UPDATE_FILE",
    os.path.join(ploutus_env.replay_dir(), "%s.market_update" % TRADING_DAY),
)
SLIPPAGE = float(os.environ.get("PLOUTUS_SLIPPAGE", "0.0"))


def main():
    log.reset("", log.INFO)

    conf.add("signal", ploutus_env.config_path("signals.conf"))
    conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
    conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))
    conf.add("risk", ploutus_env.config_path("risk.conf"))

    if not os.path.isfile(UPDATE_FILE):
        print("Missing market_update file:", UPDATE_FILE)
        print("Run first: bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py")
        sys.exit(1)

    print("Strategy     :", STRATEGY_NAME)
    print("Trading day  :", TRADING_DAY)
    print("Update file  :", UPDATE_FILE)
    print("Tick (for TD):", TICK_FILE)

    md = mkt.MdReplayer([TICK_FILE])
    td = TdMarket(md, SLIPPAGE)

    rf = backtest.RegressionFast(UPDATE_FILE, TRADING_DAY, td)
    updates = rf.run(STRATEGY_NAME, False)
    pos_sig, neg_sig = rf.get_signal()

    pnl, filled, rejected, filled_qty, cancel_qty, last_ts, slip = rf.get_stat()

    print("--- backtest result ---")
    print("updates processed :", updates)
    print("PnL               :", pnl)
    print("filled orders     :", filled)
    print("rejected orders   :", rejected)
    print("filled qty        :", filled_qty)
    print("cancel qty        :", cancel_qty)
    print("last update (ns)  :", last_ts)
    print("slippage          :", slip)
    print("pos/neg signal    :", pos_sig, neg_sig)


if __name__ == "__main__":
    main()
