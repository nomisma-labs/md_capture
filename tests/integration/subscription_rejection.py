# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Reject the first subscription while any remaining requests are still pending."""

import json

from websocket_server import receive, send


def reject(connection, venue, market):
    opcode, frame = receive(connection)
    assert opcode == 1, (opcode, frame)
    request = json.loads(frame)
    reason = 'Invalid subscription'
    if venue == 'binance':
        reply = {'id': request['id'], 'code': 2, 'msg': reason}
    elif venue == 'bitflyer':
        reply = {'jsonrpc': '2.0', 'id': request['id'], 'error': {'code': -32602, 'message': reason}}
    elif venue == 'bitget':
        reply = {'event': 'error', 'code': '30001', 'msg': reason}
    elif venue == 'bybit':
        reply = {'op': 'subscribe', 'success': False, 'ret_msg': reason}
    elif venue == 'gate':
        reply = {'channel': request['channel'], 'event': 'subscribe', 'error': {'code': 2, 'message': reason}}
    elif venue == 'hyperliquid':
        reply = {'channel': 'error', 'data': reason}
    elif venue == 'kraken':
        reply = {'method': 'subscribe', 'req_id': request['req_id'], 'success': False, 'error': reason}
    elif venue == 'kucoin':
        reply = {'id': request['id'], 'result': False, 'message': reason}
    elif venue == 'lbank' and market == 'spot':
        reply = {'action': 'subscribe', 'error': reason}
    elif venue == 'lbank' and market == 'perp':
        reply = {'tid': request['tid'], 'data': {'op': 'sub', 'code': 400, 'message': reason}}
    elif venue == 'mexc' and market == 'perp':
        reply = {'channel': 'rs.error', 'data': reason}
    elif venue == 'upbit':
        reply = {'error': {'name': 'INVALID_PARAM', 'message': reason}}
    elif venue == 'xt':
        reply = {'id': request['id'], 'code': 1, 'msg': reason}
    else:
        raise AssertionError((venue, market))
    payload = json.dumps(reply).encode()
    send(connection, payload, opcode=2 if venue == 'upbit' else 1)
    return [payload]
