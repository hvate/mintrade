import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="tcp://180.168.146.187:10013",
        broker="9999",
        user="047171",
        password="dlmia",
        type=mkt.Md.CTP);
db = db.FileSysDb("futures")
log.reset('', log.VERBOSE)
with open("instrs.txt") as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


