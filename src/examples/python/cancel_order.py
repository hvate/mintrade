import sys
import os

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
tc.place_order("ag1706", 4100, "1", prc.Tcon.GFD, prc.Tcon.OPEN)

print("to cancel: tc.cancel_order(id=<local id>) | tc. cancel_order(sysid='<sys id>')")
