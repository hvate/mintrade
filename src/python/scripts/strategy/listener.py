'''
2026 Hvate
All rights reserved.
'''
from ploutus import *
from ploutus.protobuf.subscription_t_pb2 import *
from ploutus.protobuf.market_data_t_pb2 import *
from ploutus.protobuf.order_t_pb2 import *
from ploutus.protobuf.query_t_pb2 import *

class MarketListener(callback.CallbackMarket):
    def __init__(self, md, strategy):
        callback.CallbackMarket.__init__(self, md)
        self.strategy = strategy

    def recv(self, response):
        if isinstance(response, subscription_result_t):
            self.strategy.on_ack_market(response)
        elif isinstance(response, market_data_t):
            self.strategy.on_pub_market(response)

                
class OrderListener(callback.CallbackTrader):
    def __init__(self, ts, strategy):
        callback.CallbackTrader.__init__(self, ts)
        self.strategy = strategy
        
    def recv(self, response):
        print response
        self.strategy.on_order_sts(response)
        
        '''
        if isinstance(response, order_result_t):
            print "xxx"
            self.strategy.on_order_sts(response)
        else:
            print "yyy"
        '''
