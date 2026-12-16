#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus.protobuf.market_data_t_pb2 import market_data_t
from struct import unpack

full = "--full" in sys.argv
args = [a for a in sys.argv[1:] if a != "--full"]
path = args[0] if args else ploutus_env.replay_file()
print(path)
with open(path, "rb") as f:
    header = f.read(4)
    while len(header) == 4:
        size = unpack("<I", header)[0]
        md = market_data_t()
        md.ParseFromString(f.read(size))
        if full:
            print(md)
        else:
            print(md.contract, md.tradingday, md.lastprice)
            print(md.timestamps.dataserver, md.timestamps.exchange)
        header = f.read(4)
