import sys
import os
import time
from zmqaddr import *

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.ZmqMd(PUB_ADDR, SVR_ADDR)
time.sleep(1)
db = db.FileSysDb("zmq_futures")
with open("instrs.txt") as f:
   for instr in f:
      prc.TickDumper(md, db, instr)
