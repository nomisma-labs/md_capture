# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Minimal local WebSocket server for capture integration tests."""

import base64
import hashlib
import struct


def exact(connection, count):
    data = bytearray()
    while len(data) < count:
        chunk = connection.recv(count - len(data))
        if not chunk:
            raise EOFError('connection closed')
        data.extend(chunk)
    return bytes(data)


def receive(connection):
    first, second = exact(connection, 2)
    assert second & 128
    size = second & 127
    if size == 126:
        size, = struct.unpack('!H', exact(connection, 2))
    elif size == 127:
        size, = struct.unpack('!Q', exact(connection, 8))
    assert size < 65536
    mask = exact(connection, 4)
    return first & 15, bytes(value ^ mask[index % 4] for index, value in enumerate(exact(connection, size)))


def send(connection, payload, opcode=1):
    prefix = bytes([128 | opcode])
    prefix += bytes([len(payload)]) if len(payload) < 126 else b'\x7e' + struct.pack('!H', len(payload))
    connection.sendall(prefix + payload)


def upgrade(connection):
    request = bytearray()
    while not request.endswith(b'\r\n\r\n'):
        request.extend(exact(connection, 1))
        assert len(request) < 16384
    lines = request.decode().split('\r\n')
    assert lines[0] == 'GET /feed HTTP/1.1'
    headers = dict(line.split(': ', 1) for line in lines[1:] if ': ' in line)
    key = next(value for name, value in headers.items() if name.lower() == 'sec-websocket-key')
    accept = base64.b64encode(hashlib.sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest())
    connection.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
                       b'Sec-WebSocket-Accept: ' + accept + b'\r\n\r\n')
    return {name.lower(): value for name, value in headers.items()}
