import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="tcp://139.196.228.232:5103",
        user="mdsuser003",
        password="yjl2vka9",
        type=mkt.Md.OES);

log.reset('', log.VERBOSE)
db = db.FileSysDb("oes_db")
#with open("instrs.txt") as f:
#	for instr in f:
prc.TickDumper(md, db,"600029.SH")
#with open("instrs.txt") as f:
 #   for instr in f:
  #      prc.TickDumper(md, db, instr)
while True:
	pass


