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
        topics = [f'{feed}.{symbol}' + ('.10' if feed == 'book' else '')
                  for symbol in symbols for feed in ('ticker', 'trade', 'book')]
        assert request['id'] == 1 and request['method'] == 'subscribe' and request['nonce'] > 0
        assert request['params'] == {'channels': topics}
        return [
            (first, {'id': 1, 'method': 'subscribe', 'code': 0, 'channel': f'book.{first}.10'}),
            (None, {'id': 1, 'method': 'subscribe', 'code': 0, 'result': None}),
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


def check_market(root, client, configs, venue, market, tls, certificate):
    settings = json.loads((configs / market / f'{client.name}.json').read_bytes())
    symbols = settings['md_subscriber']['subscription']['symbols']
    assert len(symbols) == 2
    # The wire spelling and the filename must agree even when the config uses mixed case.
    settings['md_subscriber']['subscription']['symbols'] = [symbol.swapcase() for symbol in symbols]
    prefix = root / market
    settings['md_sink']['md_logger']['store']['folder_prefix'] = str(prefix)
    settings['app_control']['exit_after_sec'] = 15
    config = root / f'{market}.json'
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(8)
        settings['md_subscriber']['connection'] = {'endpoint': f'wss://localhost:{listener.getsockname()[1]}/feed'}
        config.write_text(json.dumps(settings))
        env = dict(os.environ, SSL_CERT_FILE=str(certificate))
        process = subprocess.Popen([client, '--config', config], cwd=root, env=env,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            raw, _ = listener.accept()
            with raw, tls.wrap_socket(raw, server_side=True) as connection:
                connection.settimeout(6)
                upgrade(connection)
                messages, reply = exchange_messages(connection, venue, market, symbols)
                payloads = [json.dumps(document).encode() for _, document in messages]
                for payload in payloads:
                    if venue == 'htx':
                        send(connection, gzip.compress(payload), opcode=2)
                    else:
                        send(connection, payload)
                if reply:
                    assert client_message(connection) == reply
                send(connection, b'processed', opcode=9)
                assert receive(connection) == (10, b'processed')
                process.send_signal(signal.SIGINT)
                output, _ = process.communicate(timeout=5)
                assert process.returncode == 0, output
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
    session, = root.glob(f'{market}-*')
    index = session / 'meta/index.json'
    entry, = json.loads(index.read_bytes())['files']
    records = list(read_capture_lines(session / entry['path']))
    assert entry['record_count'] == len(records) == len(payloads)
    assert [record[2].encode() for record in records] == payloads
    assert entry['size_bytes'] == sum(len(record[0]) for record in records)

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
            check_market(root, args.client, args.configs, args.venue, market, tls, certificate)


if __name__ == '__main__':
    main()
