#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
Phase 1 — record market_update (tick + factors) for bridge backtest.

Pipeline: tick file -> MdReplayer -> Signal Server (Ss) -> SignalDumper -> *.market_update

Requires signals.conf / symbol_list.conf aligned with the tick contract (default rb1705).
"""

import os
import sys
from __future__ import print_function

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus import conf, mkt, prc, log

# Defaults aligned with symbol_list.conf (rb -> rb1705) and strategy_info.conf
TRADING_DAY = os.environ.get("PLOUTUS_TRADING_DAY", "20161111")
TICK_FILE = os.environ.get(
    "PLOUTUS_REPLAY_FILE",
    os.path.join(ploutus_env.replay_dir(), "rb%s.new" % TRADING_DAY),
)
UPDATE_FILE = os.environ.get(
    "PLOUTUS_MARKET_UPDATE_FILE",
    os.path.join(ploutus_env.replay_dir(), "%s.market_update" % TRADING_DAY),
)
SESSION_START = os.environ.get("PLOUTUS_SESSION_START", "09:00:00")
SESSION_END = os.environ.get("PLOUTUS_SESSION_END", "15:00:00")


def _ensure_rb_tick_file():
    """Generate rb1705 tick sample if missing (matches signals.conf port rb)."""
    if os.path.isfile(TICK_FILE):
        return
    print("Tick file missing, generating rb1705 sample:", TICK_FILE)
    import generate_replay_sample as gen

    gen.CONTRACT = "rb1705"
    gen.TRADINGDAY = TRADING_DAY
    gen.NUM_TICKS = int(os.environ.get("PLOUTUS_REPLAY_TICKS", "200"))
    gen.write_replay(
        TICK_FILE,
        gen.NUM_TICKS,
        float(os.environ.get("PLOUTUS_REPLAY_BASE_PX", "3200.0")),
    )


def main():
    log.reset("", log.INFO)

    conf.add("signal", ploutus_env.config_path("signals.conf"))
    conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
    conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))
    conf.add("risk", ploutus_env.config_path("risk.conf"))

    _ensure_rb_tick_file()

    if os.path.isfile(UPDATE_FILE):
        os.remove(UPDATE_FILE)

    print("Tick input :", TICK_FILE)
    print("Update out :", UPDATE_FILE)

    md = mkt.MdReplayer([TICK_FILE])
    # Single-thread Ss avoids map_reducer batch completing before md_cacher updates tick.
    ss = mkt.Ss(md, multithread=False)
    dumper = prc.SignalDumper(ss, UPDATE_FILE, SESSION_START, SESSION_END)

    ticks = md.run(0)
    dumper.print_stat()

    size = os.path.getsize(UPDATE_FILE) if os.path.isfile(UPDATE_FILE) else 0
    print("Replay ticks processed:", ticks)
    print("market_update bytes:", size)
    if size == 0:
        print("ERROR: no market_update written; check contract vs symbol_list.conf")
        sys.exit(1)
    print("Done. Run: bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_backtest.py")


if __name__ == "__main__":
    main()
