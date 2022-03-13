
import time
import threading
from datetime import datetime
from functools import partial
import binance.client as bcli
from twisted.internet import reactor
from binance.websockets import BinanceSocketManager
from ploutus.protobuf.market_data_t_pb2 import market_data_t

class BinanceMd(object):
    def _process_trade(self, msg):
        if 'e' in msg and msg['e'] == 'error':
            assert(False)
        else:
            contract = msg['s']
            if contract not in self._contract2depth or contract not in self._contract2kline:
                return
            depth = self._contract2depth[contract]
            kline = self._contract2kline[contract]
            trade = msg
            VOL_MULTI = 10000000000
            data = market_data_t()
            data.contract = contract
            data.timestamps.exchange = trade['T'] * 1000000
            data.timestamps.dataserver = int((datetime.utcnow() - datetime.utcfromtimestamp(0)).total_seconds() * 1000000000)
            data.lastprice = float(trade['p'])
            data.volume = int(float(trade['q']) * VOL_MULTI)
            data.turnover = float(kline['k']['q'])
            data.tradingday = datetime.fromtimestamp(data.timestamps.exchange / 1000000000).strftime("%Y%m%d")

            MAX_STEP = 5
            index = 0
            for bid in depth['bids']:
                if index >= MAX_STEP:
                    break
                t = data.bid.add()
                t.price = float(bid[0])
                t.volume = int(float(bid[1]) * VOL_MULTI)
                index += 1

            index = 0
            for ask in depth['asks']:
                if index >= MAX_STEP:
                    break
                t = data.ask.add()
                t.price = float(ask[0])
                t.volume = int(float(ask[1]) * VOL_MULTI)
                index += 1
            self.recv(data)

    def _process_kline(self, msg):
        if 'e' in msg and msg['e'] == 'error':
            assert(False)
        else:
            contract = msg['s']
            self._contract2kline[contract] = msg

    def _process_depth(self, contract, msg):
        if 'e' in msg and msg['e'] == 'error':
            assert(False)
        else:
            self._contract2depth[contract] = msg

    def __init__(self, api_key, api_secret, contracts):
        self._client = bcli.Client(api_key, api_secret)
        self._bm = BinanceSocketManager(self._client)
        self._contract2depth = {}
        self._contract2kline = {}
        for contract in contracts:
            self._bm.start_trade_socket(contract, self._process_trade)
            self._bm.start_kline_socket(contract, self._process_kline, interval='1d')
            self._bm.start_depth_socket(contract, partial(self._process_depth, contract), depth='10')
        self._thread = threading.Thread(target=self._bm.start)
        self._thread.start()

    def stop(self):
        self._bm.close()
        reactor.stop()
        self._thread.join()

    def subscribe(self, contract):
        pass

    def unsubscribe(self, contract):
        pass

    def recv(self, data):
        print data
        pass

if __name__ == "__main__":
    md = BinanceMd(
            api_key='mvZGvr03A8QDgXQWGXZ0OjMCOIkP5ydUbnjyadoEcAnWhE26qfGCSY9pxgquXdzf',
            api_secret='yX08ugjO3wDwEtURg1xxl2vGkyD5TnvR9PQh08I10nRMm4NfTJjeuGrJutqoi90N',
            contracts=['BNBBTC', 'ETCBTC'])
    time.sleep(10)
    md.stop()

