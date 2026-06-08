import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import *

log.reset('', log.INFO)

td = mkt.TdRander(pass_rate=0.5)

tc = prc.Tcon(td)
for i in range(0,6):
    tc.place_order("cu1612", "350000", "1", prc.Tcon.IOC, prc.Tcon.OPEN)

