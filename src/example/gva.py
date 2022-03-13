import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="udp://233.54.12.127:30009",
        user="udp://10.0.0.1:23501",
        type=mkt.Md.GVA);
db = db.FileSysDb("gva_futures")
log.reset('', log.VERBOSE)
with open("instrs.txt") as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


