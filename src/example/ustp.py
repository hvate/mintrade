import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="tcp://58.246.96.150:20712",
        broker="0129",
        user="012983021062",
        password="123456",
        type=mkt.Md.USTP);

db = db.FileSysDb("ustp_futures")
log.reset('', log.VERBOSE)
with open("instrs.txt") as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


