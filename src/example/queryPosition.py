import time
import datetime
from datetime import datetime
from ploutus import *
log.reset('',log.VERBOSE)
td = mkt.Td(
    ip="tcp://180.166.12.243:41205",
    broker="4020",
    user="20053",
    password="123456Aa",
    location="zce",
    type=mkt.Td.CTP)
db = db.FileSysDb("xxxx")
# query contract 
prc.QueryDumper(td,db,"output_position")
time.sleep(3)
