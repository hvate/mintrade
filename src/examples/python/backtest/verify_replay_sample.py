#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""Verify replay file: length-prefixed market_data_t records."""

from __future__ import print_function

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus.protobuf.market_data_t_pb2 import market_data_t

path = sys.argv[1] if len(sys.argv) > 1 else ploutus_env.replay_file()


def verify(path):
    ticks = []
    with open(path, "rb") as f:
        while True:
            hdr = f.read(4)
            if not hdr:
                break
            if len(hdr) != 4:
                raise ValueError("truncated size header")
            size = struct.unpack("<I", hdr)[0]
            payload = f.read(size)
            if len(payload) != size:
                raise ValueError("truncated protobuf payload")
            md = market_data_t()
            md.ParseFromString(payload)
            ticks.append(md)
    return ticks


def main():
    ticks = verify(path)
    print("path:", path)
    print("tick_count:", len(ticks))
    if not ticks:
        return
    for label, md in (("first", ticks[0]), ("last", ticks[-1])):
        print("--- %s ---" % label)
        print("  contract:", md.contract)
        print("  tradingday:", md.tradingday)
        print("  lastprice:", md.lastprice)
        print("  volume:", md.volume)
        print("  total_volume:", md.total_volume)
        print("  exchange_ts:", md.timestamps.exchange)
        print("  dataserver_ts:", md.timestamps.dataserver)
        if md.bid:
            print("  best_bid:", md.bid[0].price, md.bid[0].volume)
        if md.ask:
            print("  best_ask:", md.ask[0].price, md.ask[0].volume)


if __name__ == "__main__":
    main()
