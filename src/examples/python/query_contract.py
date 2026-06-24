
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import *
log.reset('', log.VERBOSE)
td = mkt.Td(
    ip="tcp://180.168.214.246:41205",
    broker="8070",
    user="500266",
    password="yykj1708",
    type=mkt.Td.CTP)
database = db.FileSysDb("xxxx")
# per-contract commission query (same as symbol_info_process com_file loop)
qd = prc.QueryDumper(td, database, "output_contract")
with open(ploutus_env.config_path("instrs.txt")) as f:
    for instr in f:
        instr = instr.strip()
        if not instr:
            continue
        qd.query_comission(instr)
        time.sleep(3)
