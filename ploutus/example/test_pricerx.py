import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)

files = ["example/replayed_futures/20161111"];


td = mkt.TdRander(pass_rate=1);
md = mkt.MdReplayer(files);


class P(prc.PricerX):
    def recv(self, response):
        # you can check response by 
        # isinstance(   market_data_t,
        #               subscription_result_t,
        #               unsubscription_result_t,
        #               order_result_t)
        print response

p = P(md, td)

p.subscribe('cu1701')

md.run()

p.place_order('cu1701', 100, 100, True)
