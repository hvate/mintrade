import time
from ploutus import *
log.reset('',log.VERBOSE)
td = mkt.Td(
    ip="tcp://180.168.214.246:41205",
    broker="8070",
    user="500266",
    password="yykj1708",
    type=mkt.Td.CTP)
db = db.FileSysDb("xxxx")
# query contract 
with open("instrs.txt") as f:
    for instr in f:
        qd = prc.QueryDumper(td,db,"output_contract",prc.QueryDumper.DUMP_CONTRACT,instr)
        time.sleep(3)
