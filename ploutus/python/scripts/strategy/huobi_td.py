#!/usr/bin/env python

__author__ = "Zyan Wu"
__copyright__ = "Copyright 2018 YanYun Tech Co., Ltd."

import base64
import hmac
import hashlib
import datetime
import requests
import urlparse
import urllib
import logging
import json
import threading
from time import sleep
from ploutus.protobuf.order_t_pb2 import place_order_t, order_result_t

class HuobiTd(object):
    HTTP_TIMEOUT = 5
    TRADE_URL = "https://api.huobi.pro"
    VOL_MULTI = 10000000000
    POLLING_INTERVAL = 0.2

    def _http_post_request(self, url, params, add_to_headers=None):
        headers = {
            "Accept": "application/json",
            'Content-Type': 'application/json',
            "User-Agent": "Chrome/39.0.2171.71",
            'User-Agent':'Mozilla/5.0 (Windows NT 6.1; WOW64; rv:53.0) Gecko/20100101 Firefox/53.0'
        }
        if add_to_headers:
            headers.update(add_to_headers)
        postdata = json.dumps(params)

        try:
            response = requests.post(url, postdata, headers=headers, timeout=HuobiTd.HTTP_TIMEOUT)
            if response.status_code == 200:
                return response.json()
            else:
                return response.json()
        except Exception as e:
            logging.error("httpPost failed, detail is:%s" % e)
            return {"status":"fail","msg":e}

    def _http_get_request(self, url, params, add_to_headers=None):
        headers = {
            "Content-type": "application/x-www-form-urlencoded",
            'User-Agent':'Mozilla/5.0 (Windows NT 6.1; WOW64; rv:53.0) Gecko/20100101 Firefox/53.0'
        }
        if add_to_headers:
            headers.update(add_to_headers)
        postdata = urllib.urlencode(params)
        try:
            response = requests.get(url, postdata, headers=headers, timeout=HuobiTd.HTTP_TIMEOUT)
            if response.status_code == 200:
                return response.json()
            else:
                return {"status":"fail"}
        except Exception as e:
            logging.error("httpGet failed, detail is:%s" %e)
            return {"status":"fail","msg":e}

    def _create_sign(self, pParams, method, host_url, request_path, secret_key):
        sorted_params = sorted(pParams.items(), key=lambda d: d[0], reverse=False)
        encode_params = urllib.urlencode(sorted_params)
        payload = [method, host_url, request_path, encode_params]
        payload = '\n'.join(payload)
        payload = payload.encode(encoding='UTF8')
        secret_key = secret_key.encode(encoding='UTF8')
        digest = hmac.new(secret_key, payload, digestmod=hashlib.sha256).digest()
        signature = base64.b64encode(digest)
        signature = signature.decode()
        return signature

    def _api_key_post(self, params, request_path):
        method = 'POST'
        timestamp = datetime.datetime.utcnow().strftime('%Y-%m-%dT%H:%M:%S')
        params_to_sign = {'AccessKeyId': self._access_key,
                          'SignatureMethod': 'HmacSHA256',
                          'SignatureVersion': '2',
                          'Timestamp': timestamp}

        host_url = HuobiTd.TRADE_URL
        host_name = urlparse.urlparse(host_url).hostname
        host_name = host_name.lower()
        params_to_sign['Signature'] = self._create_sign(params_to_sign, method, host_name, request_path, self._secret_key)
        url = host_url + request_path + '?' + urllib.urlencode(params_to_sign)
        return self._http_post_request(url, params)

    def _api_key_get(self, params, request_path):
        method = 'GET'
        timestamp = datetime.datetime.utcnow().strftime('%Y-%m-%dT%H:%M:%S')
        params.update({'AccessKeyId': self._access_key,
                       'SignatureMethod': 'HmacSHA256',
                       'SignatureVersion': '2',
                       'Timestamp': timestamp})

        host_name = host_url = HuobiTd.TRADE_URL
        host_name = urlparse.urlparse(host_url).hostname
        host_name = host_name.lower()

        params['Signature'] = self._create_sign(params, method, host_name, request_path, self._secret_key)
        url = host_url + request_path
        return self._http_get_request(url, params)

    def _get_account(self):
        path = "/v1/account/accounts"
        params = {}
        data = self._api_key_get(params, path)
        logging.debug('get_account return data %s', data)
        return data['data'][0]['id']

    def __init__(self, access_key, secret_key):
        self._access_key = access_key
        self._secret_key = secret_key
        self._account_id = self._get_account()
        logging.info('account id: %s', self._account_id)
        self._id2result = {}
        self._stop = False
        self._thread = threading.Thread(target=self._work)
        self._thread.start()
        self._mutex = threading.Lock()

    def stop(self):
        self._stop = True


    def _info_to_result(self, order_info, result):
        changed = False
        details = order_info['data']
        finished_at = details['finished-at']
        changed = result.done = (finished_at != 0)
        amount = float(details['field-amount'])
        if abs(amount * HuobiTd.VOL_MULTI) > abs(result.filled_volume):
            changed = True
            result.filled_volume = amount * HuobiTd.VOL_MULTI
            if result.target_vo < 0:
                result.filled_volume = -result.filled_volume
            result.remain_volume = result.target_vo - result.filled_volume
            result.avg_filled_px = details['field-cash-amount'] / details['field-amount']
        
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
            result.status = order_result_t.CANCEL
        else:
            result.status = order_result_t.PARTIAL
        return changed

    def _work(self):
        current = 0
        while self._stop == False:
            sleep(HuobiTd.POLLING_INTERVAL)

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
        source = 'api'
        symbol = order.contract
        price = order.price
        amount = abs(order.volume) / HuobiTd.VOL_MULTI
        if order.volume > 0:
            type_ = 'buy-'
        else:
            type_ = 'sell-'

        if order.time_condition == place_order_t.IOC:
            type_ += 'ioc'
        elif order.time_condition == place_order_t.GFD:
            type_ += 'limit'
        else:
            assert False

        params = {"account-id": self._account_id,
                  "amount": amount,
                  "symbol": symbol,
                  "type": type_,
                  "source": source,
                  "price": price}
        logging.debug("place_order params: %s", params)

        url = '/v1/order/orders/place'
        response = self._api_key_post(params, url)
        id_ = response['data']
        result = self._new_order_result(id_, order)
        self.recv(result)

    def _get_order_info(self, order_id):
        params = {}
        url = "/v1/order/orders/{0}".format(order_id)
        return self._api_key_get(params, url)

    def recv(self, data):
        logging.debug("recv order_result:\n%s", data)

if __name__ == '__main__':
    logging.basicConfig(format='%(levelname)s: %(message)s', level=logging.DEBUG)

    ACCESS_KEY = "755b83cb-f740b527-2b7f9195-309e2"
    SECRET_KEY = "b6ac9569-45d40320-101ea5eb-f6078"
    td = HuobiTd(ACCESS_KEY, SECRET_KEY)

    order = place_order_t()
    order.price = 0.00001
    order.volume = 10000000000
    order.contract = 'adabtc'
    order.time_condition = place_order_t.IOC
    print td.place_order(order)
    td.stop()
