import sys
import os
import time
import argparse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import *

if __name__ == "__main__":
    PARSER = argparse.ArgumentParser(
        description="Query per-contract commission via QueryDumper and append to one output file.")
    PARSER.add_argument('-opDir', help="output directory for FileSysDb", required=True)
    PARSER.add_argument('-ctOpFile', help="output file for commission query results", required=True)
    PARSER.add_argument('-contractFile', help="file with one contract id per line", required=True)
    ARGS = PARSER.parse_args()

    log.reset('', log.VERBOSE)
    td = mkt.Td(
        ip="tcp://180.168.214.246:41205",
        broker="8070",
        user="500266",
        password="yykj1708",
        type=mkt.Td.CTP)
    database = db.FileSysDb(ARGS.opDir)
    qd = prc.QueryDumper(td, database, ARGS.ctOpFile)
    with open(ARGS.contractFile, "r") as f:
        for instr in f:
            instr = instr.strip()
            if not instr:
                continue
            qd.query_comission(instr)
            time.sleep(3)
