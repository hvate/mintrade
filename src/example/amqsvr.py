import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

svr = mkt.AmqSvr(
      market=mkt.Md(
          ip="tcp://180.166.25.18:41213",
          broker="9080",
          user="11090075",
          password="110701",
          type=mkt.Md.CTP),
      host="localhost",
      port=5672,
      user="guest",
      password="guest")

