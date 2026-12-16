#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""Generate sample replay file for MdReplayer (20161111.new format)."""

from __future__ import print_function

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus.protobuf.market_data_t_pb2 import market_data_t

CONTRACT = "rb1701"
TRADINGDAY = "20161111"
NUM_TICKS = 40
TICK_NS = 500000000  # 500 ms between ticks
OUTPUT = ploutus_env.replay_file()


def _session_base_ns():
    """09:00 session open in nano_in_day space (matches C++ trading_hours / str2nano)."""
    return 9 * 3600 * 1000000000


def _make_tick(i, base_px, base_ns):
    px = base_px + (i % 7) * 10.0 - (i % 5) * 5.0
    spread = 10.0
    vol_delta = 2 + (i % 4)
    cum_vol = (i + 1) * vol_delta
    exch_ts = base_ns + i * TICK_NS
    ds_ts = exch_ts + 1000000  # +1 ms local

    md = market_data_t()
    md.contract = CONTRACT
    md.tradingday = TRADINGDAY
    md.timestamps.exchange = exch_ts
    md.timestamps.dataserver = ds_ts
    md.lastprice = px
    md.volume = vol_delta
    md.total_volume = cum_vol
    md.turnover = px * vol_delta * 5  # 5 tonnes per lot SHFE copper
    md.total_turnover = px * cum_vol * 5
    md.openinterest = 198000 + i * 12
    md.open_price = base_px
    md.highest_price = max(base_px, px)
    md.lowest_price = min(base_px - 30.0, px)
    md.prev_close_price = base_px - 120.0
    md.max_price = base_px + 2500.0
    md.min_price = base_px - 2500.0

    for level, offset in enumerate((0, 10, 20, 30, 40)):
        bid = md.bid.add()
        bid.price = px - spread - offset
        bid.volume = 8 + level * 3 + (i % 3)
        bid.orders = 2 + level
        ask = md.ask.add()
        ask.price = px + spread + offset
        ask.volume = 7 + level * 2 + (i % 4)
        ask.orders = 2 + level
    return md


def write_replay(path, num_ticks, base_px=None):
    if base_px is None:
        # cu ~47k; rb ~3k — override via arg or module BASE_PX
        base_px = globals().get("BASE_PX", 47250.0 if CONTRACT.startswith("cu") else 3200.0)
    base_ns = _session_base_ns()
    out_dir = os.path.dirname(path)
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir)

    with open(path, "wb") as f:
        for i in range(num_ticks):
            payload = _make_tick(i, base_px, base_ns).SerializeToString()
            f.write(struct.pack("<I", len(payload)))
            f.write(payload)
    return path


def main():
    num = int(sys.argv[1]) if len(sys.argv) > 1 else NUM_TICKS
    out = sys.argv[2] if len(sys.argv) > 2 else OUTPUT
    path = write_replay(out, num)
    print("Wrote %d ticks to %s" % (num, path))


if __name__ == "__main__":
    main()
