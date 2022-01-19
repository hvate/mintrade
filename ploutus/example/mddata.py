import sys
import os

sys.path.append("build/debug")
from ploutus.market_data_t_pb2 import *

with open(sys.argv[1] if len(sys.argv) > 1 else 'futures/20160823', 'rb') as f:
    bytes = f.read(4)
    while len(bytes) != 0 :
        size = int.from_bytes(bytes, byteorder='little', signed=False)
        md = market_data_t()
        md.ParseFromString(f.read(size))
        print(md.symbol)
        print(md.timestamps.dataserver)
        print(md.timestamps.exchange)
        bytes = f.read(4)
