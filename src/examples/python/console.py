import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import *

log.reset('', log.VERBOSE)

td = mkt.Td(
        ip="tcp://58.246.96.150:20711",
        broker="0129",
        user="012983021061",
        password="123456",
        location="SHFE",
        type=mkt.Td.USTP);

tc = prc.Tcon(td)
tc.place_order("rb1701", "2800", "1", prc.Tcon.IOC, prc.Tcon.OPEN)

