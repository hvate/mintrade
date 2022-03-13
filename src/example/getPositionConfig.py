import time
import argparse
import json
from ploutus import *
if __name__ == "__main__":
    PARSER = argparse.ArgumentParser()
    PARSER.add_argument('-opDir',help = "outputdir",required=True)
    PARSER.add_argument('-ctOpFile', help = "output file of contract query ", required=True)
    PARSER.add_argument('-posOpFile', help = "output file of position query ", required=True)
    PARSER.add_argument('-contract', help = "contract str", required=True)
    PARSER.add_argument('-newcfOp', help = "output file of new config, that todayPostion will be changed to yesterday position", required=True)
    ARGS = PARSER.parse_args()
    log.reset('',log.VERBOSE)
    td = mkt.Td(
        ip="tcp://180.166.12.243:41205",
        broker="4020",
        user="20053",
        password="123456Aa",
        location="zce",
        type=mkt.Td.CTP)
    db = db.FileSysDb(ARGS.opDir)
    # query contract
    qdContract = prc.QueryDumper(td,db,ARGS.ctOpFile,prc.QueryDumper.DUMP_CONTRACT,ARGS.contract)
    time.sleep(3)
    qdPosition = prc.QueryDumper(td,db,ARGS.posOpFile)
    time.sleep(2)
    f = open(ARGS.opDir + "/" + ARGS.posOpFile,"r")
    js = json.load(f)
    f.close()
    dyds = dict()
    dydl = dict()
    if js["short_yesterday"]:
        for i,j in js["short_yesterday"].items():
            if dyds.has_key(i):
                dyds[i] += j
            else:
                dyds[i] = j
    if js["short_today"]:
        for i,j in js["short_today"].items():
            if dyds.has_key(i):
                dyds[i] += j
            else:
                dyds[i] = j
    if js["long_yesterday"]:
        for i,j in js["long_yesterday"].items():
            if dydl.has_key(i):
                dydl[i] += j
            else:
                dydl[i] = j
    if js["long_today"]:
        for i,j in js["long_today"].items():
            if dydl.has_key(i):
                dydl[i] += j
            else:
                dydl[i] = j
    newJson = dict()
    newJson["short_yesterday"] = dyds
    newJson["long_yesterday"] = dydl
    newJson["short_today"] = dict()
    newJson["long_today"] = dict()
    json_dic1 = json.dumps(newJson)
    f = open(ARGS.opDir + "/" + ARGS.newcfOp,"w")
    f.write(json_dic1+"\n")
    f.close()