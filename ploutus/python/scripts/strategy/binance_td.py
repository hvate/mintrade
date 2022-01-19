#!/usr/bin/env python

__author__ = "Ping Xu"
__copyright__ = "Copyright 2018 YanYun Tech Co., Ltd."

import binance.client as bcli
import threading
from ploutus.protobuf.order_t_pb2 import place_order_t, order_result_t
from time import sleep

class BinanceTd(object):
    POLLING_INTERVAL = 0.2

    def __init__(self, api_key, api_secret):
        self._client = bcli.Client(api_key, api_secret)
        
        self._id2result = {}
        self._stop = False
        self._thread = threading.Thread(target=self._work)
        self._thread.start()
        self._mutex = threading.Lock()

    def stop(self):
        self._stop = True


    def _info_to_result(self, order_info, result):
        changed = False
        order_status = order_info['status']
        if order_status == bcli.ORDER_STATUS_CANCELED \
           or order_status == bcli.ORDER_STATUS_EXPIRED \
           or order_status == bcli.ORDER_STATUS_FILLED \
           or order_status == bcli.ORDER_STATUS_REJECTED:
            changed = True
            result.done = True
        filled_amount = float(order_info['executedQty'])
        if abs(filled_amount) > abs(result.filled_volume):
            changed = True
            result.filled_volume = filled_amount
            if result.target_vo < 0:
                result.filled_volume = -result.filled_volume
            result.remain_volume = result.target_vo - result.filled_volume
            result.avg_filled_px = order_info['price']
        
        if result.done:
            result.cancel_volume = int(result.target_vo) - result.filled_volume
            result.remain_volume = 0
            result.timestamp = self._get_nanos()
            self._mutex.acquire()
            del self._id2result[result.exchange_id]
            self._mutex.release()

        if result.filled_volume == result.target_vo:
            result.status = order_result_t.FILLED
        elif result.cancel_volume == result.target_vo:
            if status==bcli.ORDER_STATUS_CANCELED:
                result.status = order_result_t.CANCEL
            elif status==bcli.ORDER_STATUS_REJECTED:
                result.status = order_result_t.REJECT
        elif result.filled_volume != 0:
            result.status = order_result_t.PARTIAL
        elif order_status == bcli.ORDER_STATUS_NEW:
            result.status = order_rssult_t.ACCEPT
        return changed

    def _work(self):
        current = 0
        while self._stop == False:
            sleep(BinanceTd.POLLING_INTERVAL)

            if len(self._id2result) == 0:
                continue

            i = 0
            self._mutex.acquire()
            for id_ in self._id2result:
                if i == current:
                    current += 1
                    break
            result = self._id2result[id_]
            self._mutex.release()

            if result.status == order_result_t.NEW:
                result.status = order_result_t.ACCEPT
                self.recv(result)
            
            order_info = self._get_order_info(result.local_id)
            if self._info_to_result(order_info, result):
                self.recv(result)
            logging.debug("order info: %s", order_info)

            if current >= len(self._id2result):
                current = 0

    def _get_nanos(self):
        return int((datetime.datetime.utcnow() - datetime.datetime.utcfromtimestamp(0)).total_seconds() * 1000000000)

    def _new_order_result(self, id_, order):
        result = order_result_t()
        result.local_id = long(id_)
        result.timestamp = self._get_nanos()
        result.contract = order.contract
        result.exchange_id = id_
        result.status = order_result_t.NEW
        result.done = False
        result.direction = order.direction
        result.time_condition = order.time_condition
        result.remain_volume = order.volume
        result.filled_volume = 0
        result.cancel_volume = 0
        result.target_px = order.price
        result.target_vo = order.volume
        self._mutex.acquire()
        self._id2result[id_] = result
        self._mutex.release()
        return result

    def place_order(self, order):
        logging.debug("place_order protobuf:\n%s", order)
        
        symbol_ = order.contract
        price_ = order.price
        amount_ = abs(order.volume)
        if order.volume > 0:
            side_ = bcli.SIDE_BUY
        else:
            side_ = bcli.SIDE_SELL

        if order.time_condition == place_order_t.IOC:
            time_in_force_ = bcli.TIME_IN_FORCE_IOC
        elif order.time_condition == place_order_t.GFD:
            time_in_force_ = bcli.TIME_IN_FORCE_GTC
        else:
            assert False

        params = {"symbol": symbol_,
                  "side": side_,
                  "timeInForce": time_in_force_,
                  "quantity": amount_,
                  "price": price_}
        logging.debug("place_order params: %s", params)
                
        response = self._client.create_order(
            symbol = symbol_,
            side = side_,
            type = bcli.ORDER_TYPE_LIMIT,
            timeInForce = time_in_force_,
            quantity = amount_,
            price = price_)

        id_ = response['orderId']
        result = self._new_order_result(id_, order)
        self.recv(result)

    def _get_order_info(self, order_id):
        return self._client.get_order(
            symbol = self._id2result[order_id].contract,
            orderId = order_id)

    def recv(self, data):
        logging.debug("recv order_result:\n%s", data)

if __name__ == '__main__':
    logging.basicConfig(format='%(levelname)s: %(message)s', level=logging.DEBUG)

    td = BinanceTd(
        api_key='mvZGvr03A8QDgXQWGXZ0OjMCOIkP5ydUbnjyadoEcAnWhE26qfGCSY9pxgquXdzf',
        api_secret='yX08ugjO3wDwEtURg1xxl2vGkyD5TnvR9PQh08I10nRMm4NfTJjeuGrJutqoi90N')

    order = place_order_t()
    order.price = 0.00001
    order.volume = 10000000000
    order.contract = 'adabtc'
    order.time_condition = place_order_t.IOC
    print td.place_order(order)
    td.stop()
