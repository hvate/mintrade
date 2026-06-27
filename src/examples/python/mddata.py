#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus.protobuf.market_data_t_pb2 import market_data_t
from struct import unpack

_replay_path = sys.argv[1] if len(sys.argv) > 1 else ploutus_env.replay_file()
print(_replay_path)
with open(_replay_path, 'rb') as f:
    header = f.read(4)
    while len(header) != 0:
        size = unpack('<I', header)[0]
        md = market_data_t()
        md.ParseFromString(f.read(size))
        print(md.contract, md.tradingday, md.lastprice)
        print(md.timestamps.dataserver, md.timestamps.exchange)
        header = f.read(4)
