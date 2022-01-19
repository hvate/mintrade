import sys
import os
from struct import *

sys.path.append("build/debug")
from ploutus.protobuf.market_data_t_pb2 import *
with open(sys.argv[1] if len(sys.argv) > 1 else './wind/20170622', 'rb') as if_:
        bytes = if_.read(4)
        while len(bytes) == 4:
	    size=unpack("<L",bytes)[0]
  	    mkt_md=market_data_t()
	    mkt_md.ParseFromString(if_.read(size))
	   # print mkt_md.contract 
	  #  print mkt_md.timestamps.exchange
#	    print mkt_md.timestamps.dataserver
	    print mkt_md
	    bytes = if_.read(4)

