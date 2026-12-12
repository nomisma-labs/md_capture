#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Split completed capture sessions while preserving original records and publishing the index atomically."""

import argparse
from contextlib import ExitStack
from datetime import datetime, timedelta
import fcntl
import gzip
import json
import os
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory

from tools.md_capture.read_capture import read_capture_lines


def format_utc(received_us):
    stamp = datetime(1970, 1, 1) + timedelta(microseconds=received_us)
    return stamp.isoformat(sep=' ', timespec='microseconds') + 'Z'


def split_file(source, outputs, symbols, entry, record_symbol):
    writers = {}
    entries = {}
    count = size = 0
    with ExitStack() as streams:
        for line, received_us, _, document in read_capture_lines(source):
            count += 1
            size += len(line)
            instrument = record_symbol(document)
            recipients = symbols
            if instrument not in (None, ''):
                if not isinstance(instrument, str) or instrument not in symbols:
                    raise ValueError(f'{source.name}, record {count}: unconfigured symbol {instrument!r}')
                recipients = (instrument,)
            for symbol in recipients:
                if symbol not in writers:
                    name = f'{symbol}-{source.name}'
                    path = outputs / name
                    writer = gzip.open(path, 'xb', compresslevel=6) if source.suffix == '.gz' else path.open('xb')
                    writers[symbol] = streams.enter_context(writer)
                    entries[symbol] = dict(path=name, symbol=symbol, first_record_at=format_utc(received_us),
                                           last_record_at=None, record_count=0, size_bytes=0)
                writers[symbol].write(line)
                output = entries[symbol]
                output['last_record_at'] = received_us
                output['record_count'] += 1
                output['size_bytes'] += len(line)
    if count != entry['record_count'] or size != entry['size_bytes']:
        raise ValueError(f'{source.name}: record count or uncompressed size differs from the index')
    for output in entries.values():
        output['last_record_at'] = format_utc(output['last_record_at'])
    return [entries[symbol] for symbol in symbols if symbol in entries]


def prepare(session, index_path, stage, symbols, record_symbol):
    stage.mkdir()
    sources = stage / 'sources'
    outputs = stage / 'outputs'
    sources.mkdir()
    outputs.mkdir()
    os.link(index_path, stage / 'original.json')
    index = json.loads((stage / 'original.json').read_bytes())
    if not isinstance(index['files'], list):
        raise ValueError('expected a files array in the index')
    files = []
    seen = set()
    for entry in index['files']:
        name = entry['path']
        if not isinstance(name, str) or Path(name).name != name or not name.endswith(('.dat', '.dat.gz')):
            raise ValueError(f'invalid indexed filename: {name!r}')
        if name in seen:
            raise ValueError(f'duplicate indexed filename: {name}')
        seen.add(name)
        source = session / name
        if source.is_symlink() or not source.is_file():
            raise ValueError(f'expected a regular capture file: {source}')
        if any(entry[key] is None for key in ('last_record_at', 'record_count', 'size_bytes')):
            raise ValueError(f'{name}: index entry is still open')
        if 'symbol' in entry:
            files.append(entry)
            continue
        os.link(source, sources / name)
        files.extend(split_file(sources / name, outputs, symbols, entry, record_symbol))
    if not any(sources.iterdir()):
        return False
    for path in outputs.iterdir():
        if os.path.lexists(session / path.name):
            raise FileExistsError(f'output already exists: {session / path.name}')
    index['files'] = files
    (stage / 'index.json').write_text(json.dumps(index, indent=2) + '\n', encoding='utf-8')
    return True


def publish(session, index_path, stage, scratch):
    # Hard links identify this run's files if a previous invocation stopped during publication.
    if index_path.samefile(stage / 'original.json'):
        for output in (stage / 'outputs').iterdir():
            destination = session / output.name
            try:
                os.link(output, destination)
            except FileExistsError:
                if destination.is_symlink() or not destination.samefile(output):
                    raise
        os.link(stage / 'index.json', scratch / 'index.json')
        (scratch / 'index.json').replace(index_path)
    elif not index_path.samefile(stage / 'index.json'):
        raise ValueError('the session index changed while the split was pending')
    for source in (stage / 'sources').iterdir():
        original = session / source.name
        if os.path.lexists(original):
            if original.is_symlink() or not original.samefile(source):
                raise ValueError(f'original file changed while the split was pending: {original}')
            original.unlink()


def split_session(session, venue, routing):
    meta = session / 'meta'
    index_path = meta / 'index.json'
    pending = meta / f'.{venue}-symbol-split'
    with (meta / 'config.json').open(encoding='utf-8') as config:
        fcntl.flock(config, fcntl.LOCK_EX)
        symbols, record_symbol = routing(json.load(config))
        with TemporaryDirectory(dir=meta, prefix='.split-') as directory:
            scratch = Path(directory)
            if not pending.exists():
                stage = scratch / 'stage'
                if not prepare(session, index_path, stage, symbols, record_symbol):
                    return
                stage.rename(pending)
            publish(session, index_path, pending, scratch)
            pending.rename(scratch / 'done')


def splitter_cli(venue, split):
    parser = argparse.ArgumentParser(description=f'Split a completed {venue} capture into indexed per-symbol files.')
    parser.add_argument('session', type=Path, help='session folder containing meta/config.json and meta/index.json')
    args = parser.parse_args()
    try:
        split(args.session)
    except (KeyError, TypeError, ValueError, OSError, OverflowError) as error:
        print(f'{args.session}: {error}', file=sys.stderr)
        return 1
    return 0


def split_exchange(venue, record_symbol):
    def routing(config):
        subscriber = config['md_subscriber']
        market = subscriber['market']
        if market not in (f'{venue}_spot', f'{venue}_perp'):
            raise ValueError(f'expected a {venue} capture, got {market!r}')
        values = subscriber['subscription']['symbols']
        if not isinstance(values, list) or not values:
            raise ValueError('expected a nonempty subscription.symbols array')
        # Match the capture client's ASCII wire case, preserving non-ASCII exchange identifiers.
        lower, upper = 'abcdefghijklmnopqrstuvwxyz', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
        case = str.maketrans(upper, lower) if market == 'htx_spot' else str.maketrans(lower, upper)
        symbols = {}
        for value in values:
            if not isinstance(value, str) or not re.fullmatch(r'[A-Za-z0-9_@\-\u0080-\U0010ffff]+', value):
                raise ValueError(f'invalid configured symbol: {value!r}')
            symbol = value.translate(case)
            if symbol in symbols:
                raise ValueError(f'duplicate configured symbol: {symbol}')
            symbols[symbol] = None
        return symbols.keys(), lambda document: record_symbol(market, document)

    return splitter_cli(venue, lambda session: split_session(session, venue, routing))


def rpc_symbol(document):
    if document.get('method') == 'subscription':
        channel = document['params']['channel']
        name, symbol, interval = channel.split('.')
        if name not in ('book', 'ticker', 'trades') or interval != '100ms' or not symbol:
            raise ValueError(f'invalid market data channel: {channel!r}')
        return symbol
    return None
