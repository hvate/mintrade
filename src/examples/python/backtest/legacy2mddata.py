#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus.protobuf.market_data_t_pb2 import *

with open(sys.argv[1] if len(sys.argv) > 1 else ploutus_env.replay_file('20161130'), 'rb') as if_:
    with open(sys.argv[2] if len(sys.argv) > 2 else ploutus_env.replay_file('shfe_day_20161130'), 'wb') as of:
        bytes = if_.read(4)
        print(len(bytes))
        while len(bytes) == 4:
            size = int.from_bytes(bytes, byteorder='little', signed=False)
            legacy_md = legacy_market_data_t()
            legacy_md.ParseFromString(if_.read(size))
            md = market_data_t()
            md.contract = legacy_md.symbol
            md.timestamps.exchange = legacy_md.timestamps.exchange
            md.timestamps.dataserver = legacy_md.timestamps.dataserver
            md.lastprice = legacy_md.lastprice
            md.volume = legacy_md.volume
            if legacy_md.HasField('turnover'):
                md.turnover = legacy_md.turnover
            if legacy_md.HasField('openinterest'):
                md.openinterest = legacy_md.openinterest
            for legacy_bid in legacy_md.bid:
                bid = md.bid.add()
                bid.price = legacy_bid.price
                bid.volume = legacy_bid.volume
            for legacy_ask in legacy_md.ask:
                ask = md.ask.add()
                ask.price = legacy_ask.price
                ask.volume = legacy_ask.volume
            md_str = md.SerializeToString()
            md_len = len(md_str).to_bytes(4, byteorder='little', signed=False)
            of.write(md_len)
            of.write(md_str)
            bytes = if_.read(4)
            print(len(bytes))
