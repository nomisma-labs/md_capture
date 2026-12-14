# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Run a generated capture profile against a local TLS feed, then inspect the saved session."""

import argparse
import json
import os
from pathlib import Path
import signal
import socket
import ssl
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import time

import feeder_subscriptions
from subscription_rejection import reject
from websocket_server import receive, send, upgrade

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture import read_bin_capture
from tools.md_capture.read_capture import read_capture_lines


dummy_key = 'test-only-sbe-header'
binary_markets = {'mexc_spot', 'binance_spot_sbe'}


def binary_exchange(connection, name, symbols, rejected):
    opcode, frame = receive(connection)
    assert opcode == 1
    if name == 'mexc_spot':
        streams = [f'spot@public.aggre.{channel}.v3.api.pb@100ms@{symbol}' for symbol in symbols
                   for channel in ('bookTicker', 'deals', 'depth')]
        assert json.loads(frame) == {'method': 'SUBSCRIPTION', 'params': streams}
        ack = b'{"code":0,"msg":"SUBSCRIPTION"}'
        channel = streams[0].encode()
        data = b'\x0a' + bytes([len(channel)]) + channel + b'\x1a\x07BTCUSDT'
    else:
        streams = [f'{symbol.lower()}@{channel}' for symbol in symbols
                   for channel in ('bestBidAsk', 'trade', 'depth')]
        assert json.loads(frame) == {'method': 'SUBSCRIBE', 'id': 1, 'params': streams}
        ack = b'{"id":1,"result":null}'
        data = struct.pack('<HHHH', 32, 10003, 1, 0) + bytes(32)
    if rejected:
        error = b'  {"id":1,"code":2,"msg":"invalid request"}'
        send(connection, error)
        return [error]
    send(connection, ack)
    records = [ack]
    for payload in (data, b'\x00 \r\n\x00\xff', bytes(range(256)) * 40, b'{\x00\x11\x27\x01\x00\x00\x00'):
        send(connection, payload, opcode=2)
        records.append(payload)
    if name == 'mexc_spot':
        opcode, frame = receive(connection)
        assert opcode == 1 and json.loads(frame) == {'method': 'PING'}
        records.append(b'{"code":0,"msg":"PONG"}')
        send(connection, records[-1])
    return records


def exercise(connection, name, symbols, rejected):
    if name in binary_markets:
        return binary_exchange(connection, name, symbols, rejected)
    venue, market = name.rsplit('_', 1)
    if rejected:
        return reject(connection, venue, market)
    return feeder_subscriptions.exercise(connection, venue, market, symbols)


def check_config(root, client, profile, config):
    subscriber = config['md_subscriber']
    assert subscriber['connection']['endpoint'].startswith('wss://')
    app = client.stem.removesuffix('_md_capture')
    name = subscriber['market']
    if app.endswith(('_spot', '_perp', '_sbe')):
        assert name == app
    else:
        assert name == f'{app}_{profile.parent.name}'
    env = os.environ.copy()
    env.pop('BINANCE_SBE_API_KEY', None)
    command = [client, '--config', profile]
    checked = subprocess.run([*command, '--check-config=view'], capture_output=True, text=True,
                             env=env, check=True, timeout=5)
    effective = json.loads(checked.stdout)['md_subscriber']
    assert effective['market'] == name
    assert effective['connection']['endpoint'] == subscriber['connection']['endpoint']

    # A market identifier must never supply an implicit connection URL.
    missing_endpoint = root / 'missing_endpoint.json'
    connection = subscriber['connection'].copy()
    del connection['endpoint']
    missing_endpoint.write_text(json.dumps({**config, 'md_subscriber': {**subscriber, 'connection': connection}}))
    missing = subprocess.run([client, '--config', missing_endpoint, '--check-config'],
                             env=env, capture_output=True, text=True, timeout=5)
    assert missing.returncode == 1 and 'endpoint' in missing.stderr, missing


    if name == 'binance_spot_sbe':
        missing = subprocess.run(command, cwd=root, env=env, capture_output=True, text=True, timeout=5)
        assert missing.returncode == 1 and 'BINANCE_SBE_API_KEY' in missing.stderr
    first = subscriber['subscription']['symbols'][0]
    invalid = ['market=unknown', 'connection/endpoint=ws://localhost/feed',
               'subscription/symbols=[]', 'subscription/symbols=' + json.dumps([first, first]),
               'subscription/channels=["invalid"]', 'subscription/channels=["trade","trade"]']
    if 'heartbeat_sec' in subscriber['connection']:
        invalid.append('connection/heartbeat_sec=0')
    for override in invalid:
        failure = subprocess.run([*command, '--check-config', '--set', '/md_subscriber/' + override],
                                 env=env, capture_output=True, text=True, timeout=5)
        assert failure.returncode == 1 and 'md_subscriber' in failure.stderr, failure


def check_session(root, name, case, endpoint, expected, started):
    session, = root.glob(f'{case}-*')
    saved = json.loads((session / 'meta/config.json').read_bytes())['md_subscriber']
    assert saved['market'] == name and saved['connection']['endpoint'] == endpoint
    entries = json.loads((session / 'meta/index.json').read_bytes())['files']
    assert entries and sum(entry['record_count'] for entry in entries) == len(expected)
    actual = []
    for entry in entries:
        path = session / entry['path']
        assert entry['first_record_at'] and entry['last_record_at']
        if name in binary_markets:
            records = list(read_bin_capture.read_records(path))
            assert entry['size_bytes'] == sum(16 + len(payload) for _, payload in records)
        else:
            lines = list(read_capture_lines(path))
            records = [(stamp, payload.encode()) for _, stamp, payload, _ in lines]
            assert entry['size_bytes'] == sum(len(line[0]) for line in lines)
        assert len(records) == entry['record_count']
        ended = time.time_ns() // 1000
        assert all(started <= stamp <= ended for stamp, _ in records)
        actual.extend(payload for _, payload in records)
    assert actual == expected, actual


def run_capture(root, client, config, tls, certificate, rejected):
    subscriber = config['md_subscriber']
    name = subscriber['market']
    case = 'rejected' if rejected else 'accepted'
    logger = config['md_sink']['md_logger']
    logger['store']['folder_prefix'] = str(root / case)
    logger['store']['compression'] = not rejected
    logger['flush_records'] = 2
    config['app_control']['exit_after_sec'] = 15
    if 'heartbeat_sec' in subscriber['connection']:
        subscriber['connection']['heartbeat_sec'] = 1
    path = root / 'capture.json'
    path.write_text(json.dumps(config))
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(8)
        endpoint = f'wss://localhost:{listener.getsockname()[1]}/feed'
        env = dict(os.environ, SSL_CERT_FILE=str(certificate), BINANCE_SBE_API_KEY=dummy_key)
        command = [client, '--config', path, '--set', '/md_subscriber/connection/endpoint=' + endpoint]
        started = time.time_ns() // 1000
        process = subprocess.Popen(command, cwd=root, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        try:
            raw, _ = listener.accept()
            with raw, tls.wrap_socket(raw, server_side=True) as connection:
                connection.settimeout(6)
                headers = upgrade(connection)
                assert headers.get('x-mbx-apikey') == (dummy_key if name == 'binance_spot_sbe' else None)
                if name.startswith('xt_'):
                    assert 'permessage-deflate' in headers.get('sec-websocket-extensions', '')
                expected = exercise(connection, name, subscriber['subscription']['symbols'], rejected)
                if not rejected:
                    # The transport pong confirms all preceding application callbacks ran.
                    send(connection, b'processed', opcode=9)
                    assert receive(connection) == (10, b'processed')
                    process.send_signal(signal.SIGINT)
                output, _ = process.communicate(timeout=5)
                assert process.returncode == (1 if rejected else 0), output
                assert dummy_key.encode() not in output
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
    check_session(root, name, case, endpoint, expected, started)
    if name == 'binance_spot_sbe':
        assert all(dummy_key.encode() not in f.read_bytes() for f in root.rglob('*') if f.is_file())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--profile', type=Path, required=True)
    parser.add_argument('--openssl', required=True)
    args = parser.parse_args()
    with TemporaryDirectory() as directory:
        root = Path(directory)
        config = json.loads(args.profile.read_bytes())
        check_config(root, args.client, args.profile, config)
        key, certificate = root / 'key.pem', root / 'cert.pem'
        subprocess.run([args.openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-noenc', '-keyout', key,
                        '-out', certificate, '-days', '1', '-subj', '/CN=localhost',
                        '-addext', 'subjectAltName=DNS:localhost'], check=True, capture_output=True)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(certificate, key)
        for rejected in (False, True):
            run_capture(root, args.client, config, tls, certificate, rejected)


if __name__ == '__main__':
    main()
