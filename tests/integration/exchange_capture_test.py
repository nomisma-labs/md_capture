# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Check the public wire subscriptions, heartbeats, raw sessions and symbol routing over local TLS."""

import argparse
import gzip
import json
import os
from pathlib import Path
import signal
import socket
import ssl
import subprocess
import sys
from tempfile import TemporaryDirectory

from websocket_server import receive, send, upgrade


repo = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(repo))

from tools.md_capture.read_capture import read_capture_lines


def check_profile(root, client, profile, venue, market):
    config = json.loads(profile.read_bytes())
    subscriber = config['md_subscriber']
    name = f'{venue}_{market}'
    assert subscriber['market'] == name
    endpoint = subscriber['connection']['endpoint']
    assert endpoint.startswith('wss://')
    command = [client, '--config', profile, '--check-config=view']
    checked = subprocess.run(command, capture_output=True, text=True, check=True, timeout=5)
    effective = json.loads(checked.stdout)['md_subscriber']
    assert effective['market'] == name and effective['connection']['endpoint'] == endpoint

    missing = root / 'incomplete.json'
    no_connection = subscriber.copy()
    no_connection.pop('connection')
    for field, incomplete in [('connection', no_connection), ('endpoint', {**subscriber, 'connection': {}})]:
        missing.write_text(json.dumps({**config, 'md_subscriber': incomplete}))
        rejected = subprocess.run([client, '--config', missing, '--check-config'],
                                  capture_output=True, text=True, timeout=5)
        assert rejected.returncode == 1 and field in rejected.stderr, rejected

    symbol = subscriber['subscription']['symbols'][0]
    other_market = 'perp' if market == 'spot' else 'spot'
    for override in [
        'connection/endpoint=https://localhost/feed',
        'connection/endpoint=wss:///feed',
        'market=unknown',
        f'market={venue}_{other_market}',
        'subscription/symbols=' + json.dumps([symbol, symbol.swapcase()]),
        'subscription/channels=["trade","trade"]',
    ]:
        rejected = subprocess.run([*command, '--set', '/md_subscriber/' + override],
                                  capture_output=True, text=True, timeout=5)
        assert rejected.returncode == 1 and 'md_subscriber' in rejected.stderr, rejected


def client_message(connection):
    opcode, payload = receive(connection)
    assert opcode == 1, (opcode, payload)
    return json.loads(payload)


def exchange_messages(connection, venue, market, symbols):
    first, second = symbols
    request = client_message(connection)
    if venue == 'coinbase' and market == 'spot':
        assert request['type'] == 'subscribe' and request['product_ids'] == symbols
        assert set(request['channels']) == {'ticker', 'matches', 'level2_batch', 'heartbeat'}
        return [
            (None, {'type': 'subscriptions', 'channels': []}),
            (first, {'type': 'snapshot', 'product_id': first, 'asks': [], 'bids': []}),
            (second, {'type': 'match', 'product_id': second, 'price': '1.2000'}),
        ], None
    if venue in ('coinbase', 'deribit'):
        topics = [f'{feed}.{symbol}.100ms' for symbol in symbols for feed in ('ticker', 'trades', 'book')]
        assert request == {'jsonrpc': '2.0', 'id': 1, 'method': 'public/subscribe', 'params': {'channels': topics}}
        return [
            (None, {'jsonrpc': '2.0', 'id': 1, 'result': topics[::-1]}),
            (first, {'method': 'subscription', 'params': {'channel': f'book.{first}.100ms', 'data': {}}}),
            (second, {'method': 'subscription', 'params': {'channel': f'trades.{second}.100ms', 'data': [{}]}}),
        ], None
    if venue == 'crypto_com':
        topics = [f'{feed}.{symbol}' + ('.50' if feed == 'book' else '')
                  for symbol in symbols for feed in ('ticker', 'trade', 'book')]
        assert request['id'] == 1 and request['method'] == 'subscribe' and request['nonce'] > 0
        assert request['params'] == {'channels': topics, 'book_subscription_type': 'SNAPSHOT_AND_UPDATE',
                                     'book_update_frequency': 10}
        book = {'instrument_name': first, 'subscription': f'book.{first}.50', 'depth': 50}
        snapshot = {'asks': [['102', '1', '1']], 'bids': [['100', '2', '1']], 'u': 41}
        delta = {'update': {'asks': [], 'bids': [['100', '0', '0'], ['99', '3', '1']]}, 'pu': 41, 'u': 47}
        return [
            (first, {'id': 1, 'method': 'subscribe', 'code': 0, 'channel': book['subscription']}),
            (None, {'id': 1, 'method': 'subscribe', 'code': 0, 'result': None}),
            (first, {'id': -1, 'method': 'subscribe', 'code': 0,
                     'result': {**book, 'channel': 'book', 'data': [snapshot]}}),
            (first, {'id': -1, 'method': 'subscribe', 'code': 0,
                     'result': {**book, 'channel': 'book.update', 'data': [delta]}}),
            (second, {'method': 'subscribe', 'code': 0, 'result': {'instrument_name': second,
                       'subscription': f'trade.{second}', 'channel': 'trade', 'data': [{'p': '1.2000'}]}}),
            (None, {'id': 1234, 'method': 'public/heartbeat'}),
        ], {'id': 1234, 'method': 'public/respond-heartbeat'}
    topics = [f'market.{symbol}.{feed}' for symbol in symbols for feed in ('bbo', 'trade.detail', 'depth.step0')]
    requests = [request, *(client_message(connection) for _ in topics[1:])]
    assert requests == [{'sub': topic, 'id': str(i)} for i, topic in enumerate(topics, 1)]
    return [
        (first, {'subbed': f'market.{first}.depth.step0', 'status': 'ok', 'id': '3'}),
        (second, {'ch': f'market.{second}.trade.detail', 'tick': {'data': [{'price': 123}]}}),
        (None, {'ping': 1234}),
    ], {'pong': 1234}


def reject_subscription(connection, venue, market):
    request = client_message(connection)
    if venue == 'coinbase' and market == 'spot':
        return {'type': 'error', 'message': 'Subscription rejected'}
    if venue in ('coinbase', 'deribit'):
        # A valid JSON-RPC response can still omit a requested channel.
        return {'jsonrpc': '2.0', 'id': 1, 'result': request['params']['channels'][:-1]}
    if venue == 'crypto_com':
        return {'id': 1, 'method': 'subscribe', 'code': 1, 'result': None}
    # Reject the first HTX request while the next one is still scheduled.
    return {'id': request['id'], 'status': 'error', 'err-msg': 'Subscription rejected'}


def check_market(root, client, profile, venue, market, tls, certificate, *, reject=False):
    config = json.loads(profile.read_bytes())
    symbols = config['md_subscriber']['subscription']['symbols']
    assert len(symbols) == 2
    # The wire spelling and the filename must agree even when the config uses mixed case.
    config['md_subscriber']['subscription']['symbols'] = [symbol.swapcase() for symbol in symbols]
    case = f'reject_{market}' if reject else market
    prefix = root / case
    config['md_sink']['md_logger']['store']['folder_prefix'] = str(prefix)
    config['app_control']['exit_after_sec'] = 15
    config_path = root / f'{market}.json'
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(8)
        endpoint = f'wss://localhost:{listener.getsockname()[1]}/feed'
        config_path.write_text(json.dumps(config))
        env = dict(os.environ, SSL_CERT_FILE=str(certificate))
        command = [client, '--config', config_path, '--set', '/md_subscriber/connection/endpoint=' + endpoint]
        process = subprocess.Popen(command, cwd=root, env=env,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            raw, _ = listener.accept()
            with raw, tls.wrap_socket(raw, server_side=True) as connection:
                connection.settimeout(6)
                upgrade(connection)
                if reject:
                    messages, reply = [(None, reject_subscription(connection, venue, market))], None
                else:
                    messages, reply = exchange_messages(connection, venue, market, symbols)
                payloads = [json.dumps(document).encode() for _, document in messages]
                for payload in payloads:
                    if venue == 'htx':
                        send(connection, gzip.compress(payload), opcode=2)
                    else:
                        send(connection, payload)
                if reply:
                    assert client_message(connection) == reply
                if not reject:
                    send(connection, b'processed', opcode=9)
                    assert receive(connection) == (10, b'processed')
                    process.send_signal(signal.SIGINT)
                output, _ = process.communicate(timeout=5)
                assert process.returncode == (1 if reject else 0), output
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
    session, = root.glob(f'{case}-*')
    saved = json.loads((session / 'meta/config.json').read_bytes())['md_subscriber']
    assert saved['market'] == f'{venue}_{market}' and saved['connection']['endpoint'] == endpoint
    index = session / 'meta/index.json'
    entry, = json.loads(index.read_bytes())['files']
    records = list(read_capture_lines(session / entry['path']))
    assert entry['record_count'] == len(records) == len(payloads)
    assert [record[2].encode() for record in records] == payloads
    assert entry['size_bytes'] == sum(len(record[0]) for record in records)
    if reject:
        return

    splitter = repo / 'apps' / venue / f'{venue}_symbol_splitter.py'
    if venue == 'deribit':
        # The Coinbase perpetual feed shares this wire format, but its splitter must reject a Deribit session.
        wrong = repo / 'apps/coinbase/coinbase_symbol_splitter.py'
        original = index.read_bytes()
        rejected = subprocess.run([sys.executable, wrong, session], capture_output=True, text=True)
        assert rejected.returncode != 0 and 'expected a coinbase capture' in rejected.stderr
        assert index.read_bytes() == original and (session / entry['path']).is_file()
    subprocess.run([sys.executable, splitter, session], check=True)
    files = json.loads(index.read_bytes())['files']
    assert [entry['symbol'] for entry in files] == symbols
    for entry in files:
        expected = [record[0] for record, (symbol, _) in zip(records, messages) if symbol in (None, entry['symbol'])]
        with gzip.open(session / entry['path'], 'rb') as stream:
            assert stream.readlines() == expected
        assert entry['record_count'] == len(expected) and entry['size_bytes'] == sum(map(len, expected))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--configs', type=Path, required=True)
    parser.add_argument('--venue', required=True)
    parser.add_argument('--openssl', required=True)
    args = parser.parse_args()
    with TemporaryDirectory() as directory:
        root = Path(directory)
        key, certificate = root / 'key.pem', root / 'cert.pem'
        subprocess.run([args.openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-noenc', '-keyout', key,
                        '-out', certificate, '-days', '1', '-subj', '/CN=localhost',
                        '-addext', 'subjectAltName=DNS:localhost'], check=True, capture_output=True)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(certificate, key)
        for market in ('spot', 'perp'):
            profile = args.configs / market / f'{args.client.name}.json'
            check_profile(root, args.client, profile, args.venue, market)
            check_market(root, args.client, profile, args.venue, market, tls, certificate)
            check_market(root, args.client, profile, args.venue, market, tls, certificate, reject=True)


if __name__ == '__main__':
    main()
