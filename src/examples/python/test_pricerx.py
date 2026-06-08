import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import *

log.reset('', log.VERBOSE)

files = [ploutus_env.replay_file("20161111")];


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
