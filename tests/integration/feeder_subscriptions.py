# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Exercise public JSON subscriptions and heartbeats over a local WebSocket."""

import json
import time

from websocket_server import receive, send


class Feed:
    def __init__(self, connection):
        self.connection = connection
        self.records = []

    def request(self):
        opcode, payload = receive(self.connection)
        assert opcode == 1, (opcode, payload)
        return json.loads(payload)

    def publish(self, message, *, opcode=1):
        payload = json.dumps(message).encode()
        send(self.connection, payload, opcode=opcode)
        self.records.append(payload)

    def text_ping(self):
        # Plain-text heartbeats stay out of the JSON capture.
        assert receive(self.connection) == (1, b'ping')
        send(self.connection, b'pong')

    def paced_subscriptions(self, requests, ping, pong):
        # The one-second test ping may arrive before the last subscription.
        saw_ping = False
        for expected in requests:
            request = self.request()
            while request == ping:
                self.publish(pong)
                saw_ping = True
                request = self.request()
            assert request == expected, (request, expected)
        if not saw_ping:
            assert self.request() == ping
            self.publish(pong)


def binance(feed, market, symbols):
    first, second = symbols
    streams = [f'{symbol.lower()}@{topic}' for symbol in symbols
               for topic in ('bookTicker', 'trade', 'depth@100ms')]
    assert feed.request() == {'method': 'SUBSCRIBE', 'params': streams, 'id': 1}
    feed.publish({'result': None, 'id': 1})
    feed.publish({'e': 'depthUpdate', 's': first, 'U': 43, 'u': 44, 'b': [['60000', '0']], 'a': []})
    feed.publish({'e': 'trade', 's': second, 't': 7, 'p': '1200.00', 'q': '0.010'})


def bitflyer(feed, market, symbols):
    assert market == 'spot'
    first, second = symbols
    topics = [f'lightning_{name}_{symbol}' for symbol in symbols
              for name in ('ticker', 'executions', 'board_snapshot', 'board')]
    for i, topic in enumerate(topics, 1):
        assert feed.request() == {'jsonrpc': '2.0', 'method': 'subscribe', 'params': {'channel': topic}, 'id': i}
    feed.publish({'jsonrpc': '2.0', 'id': 1, 'result': True})
    feed.publish({'jsonrpc': '2.0', 'method': 'channelMessage',
                  'params': {'channel': f'lightning_board_snapshot_{first}', 'message': {'bids': [], 'asks': []}}})
    feed.publish({'jsonrpc': '2.0', 'method': 'channelMessage',
                  'params': {'channel': f'lightning_executions_{second}', 'message': [{'price': 1234}]}})


def bitget(feed, market, symbols):
    instrument = 'spot' if market == 'spot' else 'usdt-futures'
    args = [{'instType': instrument, 'topic': topic, 'symbol': symbol}
            for symbol in symbols for topic in ('ticker', 'publicTrade', 'books')]
    assert feed.request() == {'op': 'subscribe', 'args': args}
    feed.publish({'event': 'subscribe', 'arg': args[0]})
    feed.publish({'action': 'snapshot', 'arg': args[2], 'data': [{'bids': [], 'asks': []}]})
    feed.text_ping()
    feed.publish({'action': 'update', 'arg': args[4], 'data': [{'price': '1200.00'}]})


def bybit(feed, market, symbols):
    first, second = symbols
    topics = ['tickers', 'publicTrade', 'orderbook.50']
    if market == 'spot':
        topics.insert(1, 'orderbook.1')
    args = [f'{topic}.{symbol}' for symbol in symbols for topic in topics]
    assert feed.request() == {'op': 'subscribe', 'args': args}
    feed.publish({'op': 'subscribe', 'success': True})
    feed.publish({'topic': f'orderbook.50.{first}', 'type': 'snapshot', 'data': {'b': [], 'a': [], 'u': 42}})
    assert feed.request() == {'op': 'ping'}
    feed.publish({'op': 'ping', 'success': True, 'ret_msg': 'pong'})
    feed.publish({'topic': f'publicTrade.{second}', 'type': 'snapshot', 'data': [{'p': '1200.00'}]})


def gate(feed, market, symbols):
    family = 'spot' if market == 'spot' else 'futures'
    depth = 'spot.order_book' if market == 'spot' else 'futures.order_book_update'
    params = ['20', '100ms'] if market == 'spot' else ['100ms', '20']
    subscriptions = [(f'{family}.book_ticker', symbols), (f'{family}.trades', symbols)]
    subscriptions.extend((depth, [symbol, *params]) for symbol in symbols)
    for channel, payload in subscriptions:
        command = feed.request()
        assert abs(command.pop('time') - time.time()) < 10
        assert command == {'channel': channel, 'event': 'subscribe', 'payload': payload}
        feed.publish({'channel': channel, 'event': 'subscribe', 'error': None, 'result': {'status': 'success'}})
    field = 'currency_pair' if market == 'spot' else 'contract'
    feed.publish({'channel': f'{family}.trades', 'event': 'update', 'result': {field: symbols[1], 'price': '1200.00'}})


def hyperliquid(feed, market, symbols):
    first, second = symbols
    requests = [{'method': 'subscribe', 'subscription': {'type': name, 'coin': symbol}}
                for symbol in symbols for name in ('bbo', 'trades', 'l2Book')]
    feed.paced_subscriptions(requests, {'method': 'ping'}, {'channel': 'pong'})
    feed.publish({'channel': 'subscriptionResponse', 'data': requests[0]})
    feed.publish({'channel': 'l2Book', 'data': {'coin': first, 'levels': [[], []]}})
    feed.publish({'channel': 'trades', 'data': [{'coin': second, 'px': '10.2000'}]})


def kraken(feed, market, symbols):
    first, second = symbols
    for i, channel in enumerate(('ticker', 'trade', 'book'), 1):
        params = {'channel': channel, 'symbol': symbols, 'snapshot': True}
        if market == 'perp':
            params['asset_class'] = 'derivatives'
        elif channel == 'ticker':
            params['event_trigger'] = 'bbo'
        if channel == 'book':
            params['depth'] = 100
        assert feed.request() == {'method': 'subscribe', 'params': params, 'req_id': i}
    feed.publish({'method': 'subscribe', 'req_id': 1, 'success': True, 'result': {'channel': 'ticker', 'symbol': first}})
    feed.publish({'channel': 'ticker', 'type': 'snapshot', 'data': [{'symbol': first, 'bid': 1234}]})
    feed.publish({'channel': 'trade', 'type': 'update', 'data': [{'symbol': second, 'price': 1234}]})


def kucoin(feed, market, symbols):
    first, second = symbols
    kind = 'SPOT' if market == 'spot' else 'FUTURES'
    requests = []
    for symbol in symbols:
        for channel, depth in [('ticker', None), ('obu', '1'), ('trade', None), ('obu', '50')]:
            request = {'id': str(len(requests) + 1), 'action': 'SUBSCRIBE', 'tradeType': kind,
                       'channel': channel, 'symbol': symbol}
            if depth:
                request['depth'] = depth
            requests.append(request)
    feed.paced_subscriptions(requests, {'op': 'ping', 'id': 'keepalive'}, {'op': 'pong', 'id': 'keepalive'})
    feed.publish({'id': '1', 'result': True})
    feed.publish({'T': f'obu.{kind}', 'dp': '1', 't': 'snapshot', 'd': {'a': [], 'b': [], 's': first}})
    feed.publish({'T': f'trade.{kind}', 'd': {'s': second, 'p': '12.5000'}})


def lbank(feed, market, symbols):
    first, second = symbols
    topics = [(symbol, topic) for symbol in symbols for topic in ('tick', 'trade', 'depth')]
    if market == 'spot':
        for symbol, topic in topics:
            request = {'action': 'subscribe', 'subscribe': topic, 'pair': symbol}
            if topic == 'depth':
                request['depth'] = '100'
            assert feed.request() == request
        feed.publish({'type': 'tick', 'pair': first, 'tick': {'usd': 60000}})
        feed.publish({'type': 'depth', 'pair': second, 'depth': {'bids': [['2000', '1']], 'asks': []}})
        feed.publish({'action': 'ping', 'ping': '0095-feed'})
        assert feed.request() == {'action': 'pong', 'pong': '0095-feed'}
        return

    # Perpetuals use a timestamped client ping interleaved with subscriptions.
    requests = [feed.request() for _ in range(len(topics) + 1)]
    ping, = [request for request in requests if request['op'] == 'ping']
    assert abs(ping['ts'] - time.time() * 1000) < 10000
    requests.remove(ping)
    for index, ((symbol, topic), request) in enumerate(zip(topics, requests, strict=True), 1):
        timestamp = request.pop('ts')
        assert isinstance(timestamp, int) and abs(timestamp - time.time() * 1000) < 10000
        params = {'pairs': [symbol]}
        if topic == 'depth':
            params['l'] = 25
        assert request == {'op': 'sub', 'tid': str(index), 'tps': [{'t': topic, 'ch': 'linear', 'p': params}]}
    feed.publish({'op': 'pong', 'ts': ping['ts']})
    feed.publish({'op': 'ping', 'ts': 1797110398198})
    assert feed.request() == {'op': 'pong', 'ts': 1797110398198}
    feed.publish({'tid': '1', 'data': {'op': 'sub', 'code': 200, 'message': 'success'}})
    feed.publish({'tps': {'ch': 'linear', 't': 'tick'}, 'data': {'s': first, 'p': '60000'}})
    feed.publish({'tps': {'ch': 'linear', 't': 'trade'}, 'data': {'s': second, 'x': [{'p': '2000'}]}})


def mexc(feed, market, symbols):
    assert market == 'perp'
    first, second = symbols
    requests = []
    for symbol in symbols:
        for method in ('sub.ticker', 'sub.deal', 'sub.depth.full'):
            params = {'symbol': symbol}
            if method == 'sub.depth.full':
                params['limit'] = 5
            requests.append({'method': method, 'param': params, 'gzip': False})
    feed.paced_subscriptions(requests, {'method': 'ping'}, {'channel': 'pong', 'data': 1234})
    feed.publish({'channel': 'rs.sub.ticker', 'data': 'success'})
    feed.publish({'channel': 'push.deal', 'symbol': first, 'data': [{'p': 60000, 'v': 1}]})
    feed.publish({'channel': 'push.depth.full', 'symbol': second, 'data': {'asks': [], 'bids': [[2000, 1, 1]]}})


def upbit(feed, market, symbols):
    assert market == 'spot'
    first, second = symbols
    assert feed.request() == [{'ticket': 'nomisma-md'}, {'type': 'ticker', 'codes': symbols},
                              {'type': 'trade', 'codes': symbols}, {'type': 'orderbook', 'codes': symbols},
                              {'format': 'DEFAULT'}]
    # Upbit carries UTF-8 JSON in binary WebSocket frames.
    feed.publish({'type': 'ticker', 'code': first, 'trade_price': 100}, opcode=2)
    feed.publish({'type': 'orderbook', 'code': second, 'orderbook_units': []}, opcode=2)


def xt(feed, market, symbols):
    first, second = symbols
    spot = market == 'spot'
    topics = []
    for symbol in symbols:
        topics.extend([
            f'ticker@{symbol}' if spot else f'agg_ticker@{symbol}',
            f'trade@{symbol}',
            f'depth@{symbol},20' if spot else f'depth_update@{symbol},100ms',
        ])
    method = 'subscribe' if spot else 'SUBSCRIBE'
    assert feed.request() == {'method': method, 'params': topics, 'id': '1'}
    feed.text_ping()
    feed.publish({'id': '1', 'code': 0, 'msg': 'success'})
    feed.publish({'topic': 'trade', 'event': f'trade@{first}', 'data': {'s': first, 'p': '60000'}})
    feed.publish({'topic': 'depth' if spot else 'depth_update', 'event': topics[-1], 'data': {'s': second, 'a': []}})


def exercise(connection, venue, market, symbols):
    handlers = {
        'binance': binance, 'bitflyer': bitflyer, 'bitget': bitget, 'bybit': bybit,
        'gate': gate, 'hyperliquid': hyperliquid, 'kraken': kraken, 'kucoin': kucoin,
        'lbank': lbank, 'mexc': mexc, 'upbit': upbit, 'xt': xt,
    }
    assert market in ('spot', 'perp') and len(symbols) == 2
    feed = Feed(connection)
    handlers[venue](feed, market, symbols)
    return feed.records
