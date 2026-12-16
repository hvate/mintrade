#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
只读打印 market_update 文件中的 tick 与因子（Ss + SignalDumper 的输出格式）。

不启动 Signal Server；需先运行 dump_market_update.py 生成 *.market_update。
演示 PUB_SIG 合并后的因子如何落在 market_update_t.signals 中。
"""

from __future__ import print_function

import os
import sys
from struct import unpack

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()

from ploutus.protobuf.market_update_t_pb2 import market_update_t

TRADING_DAY = os.environ.get("PLOUTUS_TRADING_DAY", "20161111")
UPDATE_FILE = os.environ.get(
    "PLOUTUS_MARKET_UPDATE_FILE",
    os.path.join(ploutus_env.replay_dir(), "%s.market_update" % TRADING_DAY),
)
MAX_ROWS = int(os.environ.get("PLOUTUS_PRINT_MAX_ROWS", "20"))


def _format_signals(signals):
    parts = []
    for sig in signals:
        parts.append("%s=%.6g" % (sig.name, sig.value))
    return "  ".join(parts) if parts else "(no signals)"


def main():
    if not os.path.isfile(UPDATE_FILE):
        print("Missing market_update:", UPDATE_FILE)
        print("Run: bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py")
        sys.exit(1)

    print("market_update:", UPDATE_FILE)
    print("max rows     :", MAX_ROWS)
    print("---")

    rows = 0
    with open(UPDATE_FILE, "rb") as f:
        header = f.read(4)
        while header:
            if len(header) != 4:
                break
            size = unpack("<I", header)[0]
            payload = f.read(size)
            upd = market_update_t()
            upd.ParseFromString(payload)
            md = upd.market_data
            print(
                "[%d] %s last=%.4f exch_ts=%s"
                % (rows, md.contract, md.lastprice, md.timestamps.exchange)
            )
            print("     factors:", _format_signals(upd.signals))
            rows += 1
            if rows >= MAX_ROWS:
                print("... (truncated, set PLOUTUS_PRINT_MAX_ROWS to see more)")
                break
            header = f.read(4)

    if rows == 0:
        print("ERROR: file empty or corrupt")
        sys.exit(1)
    print("---")
    print("rows printed:", rows)


if __name__ == "__main__":
    main()
