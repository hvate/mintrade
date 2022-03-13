import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.INFO)

td = mkt.TdRander(pass_rate=0.5)

tc = prc.Tcon(td)
for i in range(0,6):
    tc.place_order("cu1612", "350000", "1", prc.Tcon.IOC, prc.Tcon.OPEN)

