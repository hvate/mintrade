import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

# make sure you have all parameters right.
md = mkt.Md(
        ip="tcp://58.246.96.150:20712",
        broker="1", # client id
        user="012983021062",
        password="123456",
        location="sh", # or "sz"
        type=mkt.Md.XTP);

db = db.FileSysDb("xtp_futures")
log.reset('', log.VERBOSE)

# make sure you have contracts in instrs.txt
with open("instrs.txt") as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


