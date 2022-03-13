import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)
# make sure you set them correctly.
md = mkt.Md(
        ip="tcp://58.246.96.150:20712",
        broker="0", # client id
        user="012983021062",
        password="123456",
        location="sh", # or "sz"
        type=mkt.Md.XTP);
td = mkt.Td(
        ip="tcp://58.246.96.150:20711",
        broker="0", # client id
        user="012983021061",
        password="123456",
        location="sh", # or "sz"
        type=mkt.Td.XTP);

# make sure you have things set correctly.
tr = prc.CondTrader(md, td, "cu1612", ">0", "1", "35000", "bi")


