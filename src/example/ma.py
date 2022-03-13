import sys
import os

#sys.path.insert(0, "/shared/Dev/ploutus/ploutus/build/debug")

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="192.168.16.81:42000",
        type=mkt.Md.MA)

db = db.FileSysDb("futures")
log.reset('', log.VERBOSE)
with open("instrs.txt") as f:
    for instr in f:
        prc.TickDumper(md, db, instr)

