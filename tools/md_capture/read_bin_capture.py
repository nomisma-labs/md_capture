#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Read NMD1 records from a binary capture, preserving every byte of the exchange payload."""

import argparse
import base64
import gzip
import json
from pathlib import Path
import struct
import sys
import zlib


header = struct.Struct('<4sqI')


def read_records(path, recover=False):
    """Yield (Unix microseconds, payload bytes) for each complete record."""
    open_capture = gzip.open if Path(path).suffix == '.gz' else open
    with open_capture(path, 'rb') as stream:
        while True:
            offset = stream.tell()
            try:
                raw = stream.read(header.size)
                if not raw:
                    return
                if len(raw) != header.size:
                    raise ValueError('truncated record header')
                magic, received_us, length = header.unpack(raw)
                if magic != b'NMD1':
                    raise ValueError('expected an NMD1 binary record')
                if length > 256 * 1024 * 1024:
                    raise ValueError('payload exceeds reader limit of 256 MiB')
                payload = stream.read(length)
                if len(payload) != length:
                    raise ValueError('truncated payload')
                yield received_us, payload
            except (ValueError, EOFError, gzip.BadGzipFile, zlib.error) as error:
                if not recover:
                    raise ValueError(f'{path}: byte {offset}: {error}') from error
                print(f'{path}: recovery stopped at byte {offset}: {error}', file=sys.stderr)
                return


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', type=Path, nargs='+')
    parser.add_argument('--recover', action='store_true', help='emit only complete records before a damaged tail')
    args = parser.parse_args()
    try:
        for path in args.files:
            for received_us, payload in read_records(path, args.recover):
                print(json.dumps({'file': str(path), 'received_us': received_us,
                                  'data_base64': base64.b64encode(payload).decode('ascii')}))
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
