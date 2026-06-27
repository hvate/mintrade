#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
from struct import *

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus.protobuf.market_data_t_pb2 import *

with open(sys.argv[1] if len(sys.argv) > 1 else ploutus_env.replay_file('20170622'), 'rb') as if_:
        bytes = if_.read(4)
        while len(bytes) == 4:
	    size=unpack("<L",bytes)[0]
  	    mkt_md=market_data_t()
	    mkt_md.ParseFromString(if_.read(size))
	    #print mkt_md.contract 
	    #print mkt_md.timestamps.exchange
        #print mkt_md.timestamps.dataserver
	    print mkt_md
	    bytes = if_.read(4)

