import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)
md = mkt.Md(
        ip="tcp://58.246.96.150:20712",
        broker="0129",
        user="012983021062",
        password="123456",
        type=mkt.Md.USTP);
td = mkt.Td(
        ip="tcp://58.246.96.150:20711",
        broker="0129",
        user="012983021061",
        password="123456",
        location="SHFE",
        type=mkt.Td.USTP);

tr = prc.CondTrader(md, td, "cu1612", ">0", "1", "35000", "bi")


