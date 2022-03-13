import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

md = mkt.Md(
        ip="tcp://121.34.252.196:9061",
        user="10050017",
        password="123456",
	location="SH",
        type=mkt.Md.WIND_HIGH);

log.reset('', log.VERBOSE)
db = db.FileSysDb("wind")
#with open("instrs.txt") as f:
#	for instr in f:
#prc.TickDumper(md,db,"510050")
#with open("instrs.txt") as f:
 #   for instr in f:
  #      prc.TickDumper(md, db, instr)
while True:
	pass


