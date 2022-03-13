import time
import argparse
import json
from ploutus import *
if __name__ == "__main__":
    PARSER = argparse.ArgumentParser()
    PARSER.add_argument('-opDir',help = "outputdir",required=True)
    PARSER.add_argument('-ctOpFile', help = "output file of contract query ", required=True)
    PARSER.add_argument('-contractFile', help = "file with all contract str", required=True)
    ARGS = PARSER.parse_args()
    log.reset('',log.VERBOSE)
    td = mkt.Td(
        ip="tcp://180.168.214.246:41205",
        broker="8070",
        user="500266",
        password="yykj1708",
        type=mkt.Td.CTP)
    db = db.FileSysDb(ARGS.opDir)
    with open(ARGS.contractFile, "r") as f:
       for instr in f:
           prc.QueryDumper(td,db,ARGS.ctOpFile,prc.QueryDumper.DUMP_CONTRACT,instr)
           time.sleep(3)

