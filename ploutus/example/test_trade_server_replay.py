import sys
import os

sys.path.insert(0, "/shared/Dev/ploutus/ploutus/build/debug")
#sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)

files = ["/shared/Downloads/shfe/20161111.new"];


td = mkt.TdRander(pass_rate=1);
md = mkt.MdReplayer(files);
#md.run

#td = mkt.Td(
#        ip="tcp://58.246.96.150:20711",
#        broker="0129",
#        user="012983021061",
#        password="123456",
#        location="SHFE",
#        type=mkt.Td.USTP);

#md = mkt.Md(
#        ip="tcp://58.246.96.150:20712",
#        broker="0129",
#        user="01298302106103",
#        password="123456",
#        type=mkt.Md.USTP);


ts = mkt.Ts(td)
ss = mkt.Ss(md)
strat = prc.Strategy(ss, ts)
#strat.start()
#md.run()
