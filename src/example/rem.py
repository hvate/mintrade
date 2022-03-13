import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="tcp://183.129.220.106:40006",
        broker="",
        user="000227",
        password="7",
        type=mkt.Md.REM);

db = db.FileSysDb("rem_futures")
log.reset('', log.VERBOSE)
with open("instrs.txt") as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


