import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.AmqMd(
      host="localhost",
      port=5672,
      user="guest",
      password="guest")
db = db.FileSysDb("amq_futures")
with open("instrs.txt") as f:
   for instr in f:
      prc.TickDumper(md, db, instr)
