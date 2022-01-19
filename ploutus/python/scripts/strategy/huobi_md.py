# -*- coding: utf-8 -*-
#author: 半熟的韭菜

from websocket import create_connection, WebSocketException, WebSocketConnectionClosedException, WebSocketTimeoutException
from gzip import GzipFile
from StringIO import StringIO
import threading
import json
import time
import sys
from datetime import datetime
from ploutus.protobuf.market_data_t_pb2 import market_data_t
import logging

class HuobiMd(object):
    def _create_ws(self):
        self._ws = create_connection("wss://api.huobipro.com/ws")

    def __init__(self):
        self._create_ws()
        self._stop = False
        self._contract2kline = {}
        self._contract2depth = {}
        self._contracts = set()
        self._mutex = threading.Lock()
        self._thread = threading.Thread(target=self._work)
        self._thread.start()

    def _send_subscribe(self, contract):
        tsub = """{"sub": "market.%s.trade.detail","id": "tid%s"}""" % (contract, contract)
        self._ws.send(tsub)
        ksub = """{"sub": "market.%s.kline.1day","id": "kid%s"}""" % (contract, contract)
        self._ws.send(ksub)
        dsub = """{"sub": "market.%s.depth.step0", "id": "did%s"}""" % (contract, contract)
        self._ws.send(dsub)

    def subscribe(self, contract):
        self._mutex.acquire()
        try:
            self._send_subscribe(contract)
            self._contracts.add(contract)
        finally:
            self._mutex.release()

    def unsubscribe(self, contract):
        self._mutex.acquire()
        try:
            tuns = """{"unsub": "market.%s.trade.detail","id": "tid%s"}""" % (contract, contract)
            self._ws.send(tuns)
            kuns= """{"unsub": "market.%s.kline.1day","id": "kid%s"}""" % (contract, contract)
            self._ws.send(kuns)
            duns = """{"unsub": "market.%s.depth.step0", "id": "did%s"}""" % (contract, contract)
            self._ws.send(duns)
            self._contracts.remove(contract)
        finally:
            self._mutex.release()

    def stop(self):
        self._stop = True

    def _get_data(self, contract, kline, depth, trade):
        data = market_data_t()
        data.contract = contract
        data.timestamps.exchange = trade['ts'] * 1000000
        data.timestamps.dataserver = int((datetime.utcnow() - datetime.utcfromtimestamp(0)).total_seconds() * 1000000000)
        data.lastprice = trade['price']
        VOL_MULTI = 10000000000
        data.volume = int(trade['amount'] * VOL_MULTI)
        data.turnover = kline['tick']['vol']
        data.tradingday = datetime.fromtimestamp(data.timestamps.exchange / 1000000000).strftime("%Y%m%d")

        MAX_STEP = 5
        index = 0
        for bid in depth['tick']['bids']:
            if index >= MAX_STEP:
                break
            t = data.bid.add()
            t.price = float(bid[0])
            t.volume = int(float(bid[1]) * VOL_MULTI)
            index += 1

        index = 0
        for ask in depth['tick']['asks']:
            if index >= MAX_STEP:
                break
            t = data.ask.add()
            t.price = float(ask[0])
            t.volume = int(float(ask[1]) * VOL_MULTI)
            index += 1

        return data

    def _work(self):
        while self._stop == False:
            self._mutex.acquire()
            try:
                if self._ws is None:
                    self._create_ws()
                    for contract in self._contracts:
                        self._send_subscribe(contract)
                compressData = self._ws.recv()
                result = GzipFile(fileobj=StringIO(compressData)).read().decode('utf-8')
            except:
                e = sys.exc_info()[0]
                logging.warning(e)
                del self._ws
                self._ws = None
                time.sleep(1)
                continue
            finally:
                self._mutex.release()
            if result[:7] == '{"ping"':
                ts = result[8:21]
                pong='{"pong":'+ts+'}'
                self._ws.send(pong)
            else:
                result = json.loads(result)
                if 'status' in result:
                    continue
                else:
                    parts = result['ch'].split('.')
                    contract = parts[1]
                    if parts[-2] == 'kline':
                        self._contract2kline[contract] = result
                    elif parts[-2] == 'depth':
                        self._contract2depth[contract] = result
                        logging.debug(result)
                    elif parts[-2] == 'trade' and contract in self._contract2kline and contract in self._contract2depth and len(result['tick']['data']):
                        kline = self._contract2kline[contract]
                        depth = self._contract2depth[contract]
                        trade = result['tick']['data'][0]
                        self.recv(self._get_data(contract, kline, depth, trade))

    def recv(self, data):
        print data
        pass

if __name__ == '__main__':
    logging.basicConfig(format='%(levelname)s: %(message)s', level=logging.DEBUG)
    hb = HuobiMd()
    hb.subscribe('adabtc')
    time.sleep(10)
    hb.stop()

