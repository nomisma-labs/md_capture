#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Add per-file statistics to meta/index.json in completed text capture sessions."""

import argparse
from datetime import datetime, timedelta, timezone
from enum import Enum, auto
import fcntl
import json
from math import sqrt
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.read_capture import read_capture_lines


class Skip(Enum):
    control = auto()
    no_timestamp = auto()


# Keep nanoseconds through subtraction so even sub-microsecond negative delays count.
epoch = datetime(1970, 1, 1, tzinfo=timezone.utc)
lbank_zone = timezone(timedelta(hours=8))


def iso_ns(value, zone=timezone.utc):
    # Python 3.10's fromisoformat accepts neither Z nor arbitrary fractional precision.
    match = re.fullmatch(r'(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)(?:\.(\d{1,9}))?(Z|[+-]\d\d:\d\d)?', value)
    if not match:
        raise ValueError(f'invalid ISO timestamp {value!r}')
    seconds, fraction, offset = match.groups()
    if offset == 'Z':
        zone = timezone.utc
    if offset and offset != 'Z':
        stamp = datetime.fromisoformat(seconds + offset)
    else:
        stamp = datetime.fromisoformat(seconds).replace(tzinfo=zone)
    return ((stamp - epoch) // timedelta(seconds=1)) * 1_000_000_000 + int((fraction or '').ljust(9, '0'))


def milliseconds_ns(value):
    return int(value) * 1_000_000


def timestamp_parser(fields, control, *, convert=milliseconds_ns, untimed=None):
    """Match only the venue's timestamp keys, including repeated keys in batches."""
    field = re.compile(r'"(?:' + fields + r')"\s*:\s*(?:"([^"]*)"|([^,}\s]*))(?=\s*[,}])')
    is_control = re.compile(control).search

    def parse(text):
        text = text.strip()
        if not text.startswith('{') or not text.endswith('}'):
            raise ValueError('expected a market data object')
        if is_control(text):
            return Skip.control
        latest = max((convert(m[1] if m[1] is not None else m[2]) for m in field.finditer(text)), default=None)
        if latest is None:
            if untimed and untimed(text):
                return Skip.no_timestamp
            raise ValueError(f'missing exchange timestamp ({fields})')
        return latest

    return parse


def binance_book_ticker(text):
    # The spot bookTicker omits the event type and event time.
    return '"e"' not in text and all(key in text for key in ('"u"', '"s"', '"b"', '"B"', '"a"', '"A"'))


xt_depth = re.compile(r'"topic"\s*:\s*"depth"').search
xt_ack = r'"code"\s*:\s*0\b'
xt_spot_time = timestamp_parser('t', xt_ack, untimed=xt_depth)


def xt_spot(text):
    stamp = xt_spot_time(text)
    # Limited depth snapshots can repeat the sequence ID in the apparent time field.
    if xt_depth(text):
        sequence = re.search(r'"i"\s*:\s*"?(\d+)', text)
        if sequence and stamp == milliseconds_ns(sequence[1]):
            return Skip.no_timestamp
    return stamp


rpc = timestamp_parser('timestamp', r'"result"\s*:|"method"\s*:\s*"heartbeat"')
snapshot = re.compile(r'"type"\s*:\s*"snapshot"').search

# Both markets share the same feed unless the subscription protocol differs.
shared = {
    'bitget': timestamp_parser('ts', r'"event"\s*:\s*"subscribe"'),
    'bybit': timestamp_parser('ts', r'"op"\s*:\s*"(?:subscribe|ping|pong)"'),
    'crypto_com': timestamp_parser('t', r'"method"\s*:\s*"public/heartbeat"|"result"\s*:\s*null|'
                                        r'"channel"\s*:\s*"(?:book\.[^"]+\.\d+|(?:ticker|trade)\.[^"]+)"'),
    'deribit': rpc,
    'gate': timestamp_parser('time_ms', r'"event"\s*:\s*"subscribe"'),
    'htx': timestamp_parser('ts|quoteTime', r'"(?:ping|subbed)"\s*:'),
    'hyperliquid': timestamp_parser('time', r'"channel"\s*:\s*"(?:subscriptionResponse|pong)"'),
    'kraken': timestamp_parser('timestamp', r'"channel"\s*:\s*"(?:status|heartbeat)"|'
                                            r'"method"\s*:\s*"(?:subscribe|pong)"', convert=iso_ns,
                               untimed=snapshot),
    'kucoin': timestamp_parser('P', r'"message"\s*:\s*"welcome"|"result"\s*:\s*true|"op"\s*:\s*"pong"',
                               convert=int),
    'okx': timestamp_parser('ts', r'"event"\s*:\s*"(?:subscribe|notice)"'),
}
parsers = {f'{venue}_{market}': parse for venue, parse in shared.items() for market in ('spot', 'perp')}
parsers.update({
    'binance_spot': timestamp_parser('E', r'"result"\s*:\s*null', untimed=binance_book_ticker),
    'binance_perp': timestamp_parser('E', r'"result"\s*:\s*null'),
    'bitflyer_spot': timestamp_parser('timestamp|exec_date', r'"result"\s*:\s*true', convert=iso_ns,
                                      untimed=re.compile(r'"channel"\s*:\s*"lightning_board_').search),
    'coinbase_spot': timestamp_parser('time', r'"type"\s*:\s*"(?:subscriptions|heartbeat)"',
                                      convert=iso_ns, untimed=snapshot),
    'coinbase_perp': rpc,
    'lbank_spot': timestamp_parser('TS', r'"action"\s*:\s*"ping"', convert=lambda value: iso_ns(value, lbank_zone)),
    'lbank_perp': timestamp_parser('ts', r'"op"\s*:\s*"(?:sub|ping|pong)"'),
    'mexc_perp': timestamp_parser('ts', r'"channel"\s*:\s*"(?:rs\.sub\.|pong")'),
    'upbit_spot': timestamp_parser('timestamp', r'"status"\s*:\s*"UP"'),
    'xt_spot': xt_spot,
    'xt_perp': timestamp_parser('t', xt_ack),
})


def file_stats(session, entry, parse):
    name = entry['path']
    if not isinstance(name, str) or Path(name).name != name or not name.endswith(('.dat', '.dat.gz')):
        raise ValueError(f'invalid indexed filename {name!r}')
    path = session / name
    if path.is_symlink() or not path.is_file():
        raise ValueError('expected a regular capture file')
    if any(entry[key] is None for key in ('last_record_at', 'record_count', 'size_bytes')):
        raise ValueError('index entry is still open')
    if not all(isinstance(entry[key], str) for key in ('first_record_at', 'last_record_at')):
        raise ValueError('invalid receive times in the index')
    first = datetime.fromisoformat(entry['first_record_at'].removesuffix('Z'))
    last = datetime.fromisoformat(entry['last_record_at'].removesuffix('Z'))
    seconds = (last - first).total_seconds()
    if seconds < 0:
        raise ValueError('last receive time precedes first receive time')

    count = size = controls = untimed = negatives = 0
    total = squares = 0
    for line, received_us, _, origin_ns in read_capture_lines(path, parse_payload=parse):
        count += 1
        size += len(line)
        if origin_ns is Skip.control:
            controls += 1
            continue
        if origin_ns is Skip.no_timestamp:
            untimed += 1
            continue
        latency = received_us * 1000 - origin_ns
        if latency < 0:
            negatives += 1
        else:
            total += latency
            squares += latency * latency

    if count != entry['record_count'] or size != entry['size_bytes']:
        raise ValueError('record count or uncompressed size differs from the index')

    timed = count - controls - untimed
    valid = timed - negatives
    # Integer sums keep the population variance exact until the square root.
    return {
        'skipped_control_count': controls,
        'skipped_no_timestamp_count': untimed,
        'negative_latency_count': negatives,
        'negative_latency_ratio': negatives / timed if timed else None,
        'mean_latency_us': total / (valid * 1000) if valid else None,
        'stddev_latency_us': sqrt(valid * squares - total * total) / (valid * 1000) if valid else None,
        'updates_per_second': entry['record_count'] / seconds if seconds else None,
        'bytes_per_second': entry['size_bytes'] / seconds if seconds else None,
    }


def update_session(session):
    meta = session / 'meta'
    index_path = meta / 'index.json'
    with (meta / 'config.json').open(encoding='utf-8') as config:
        # Serialize index changes with the symbol splitter, including interrupted splits.
        fcntl.flock(config, fcntl.LOCK_EX)
        subscriber = json.load(config)['md_subscriber']
        if not isinstance(subscriber, dict):
            raise ValueError('expected an md_subscriber object')
        market = subscriber.get('market')
        if market in ('binance_spot_sbe', 'mexc_spot'):
            print(f'{session}: skipping binary market {market}')
            return True
        # OKX selects spot and perpetuals by instrument ID and omits market.
        parse = shared['okx'] if 'market' not in subscriber else parsers.get(market)
        if parse is None:
            raise ValueError(f'unsupported market {market!r}')
        if any(meta.glob('.*-symbol-split')):
            raise ValueError('finish the pending symbol split first')
        original = index_path.read_bytes()
        index = json.loads(original)
        if not isinstance(index['files'], list):
            raise ValueError('expected a files array in the index')

        changed = failed = False
        for position, entry in enumerate(index['files']):
            try:
                stats = file_stats(session, entry, parse)
            except (OSError, ValueError, KeyError, TypeError, OverflowError) as error:
                name = entry.get('path', position) if isinstance(entry, dict) else position
                print(f'{session}: skipping {name}: {error}', file=sys.stderr)
                failed = True
                continue
            if stats != entry.get('stats'):
                entry['stats'] = stats
                changed = True
            print(f"{session / entry['path']}: {entry['record_count']} records, "
                  f"{stats['negative_latency_count']} negative, {stats['skipped_control_count']} controls, "
                  f"{stats['skipped_no_timestamp_count']} without timestamps")

        if changed:
            with TemporaryDirectory(dir=meta, prefix='.stats-') as directory:
                staged = Path(directory) / 'index.json'
                staged.write_text(json.dumps(index, indent=2) + '\n', encoding='utf-8')
                if index_path.read_bytes() != original:
                    raise ValueError('session index changed during analysis')
                staged.replace(index_path)
        return not failed


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog="""Each message contributes one latency, receive time minus the latest exchange timestamp.
The negative ratio uses all timed messages. The mean and population standard deviation
use only nonnegative latencies in microseconds. Rates include all records and uncompressed
bytes between the first and last receive times. Undefined values are null.

Accepts original and symbol-split .dat and .dat.gz files. Binary markets are skipped.
A file error leaves that entry unchanged, continues with other files and returns
a nonzero exit status. Rerun after splitting to calculate stats for the new files.

Example from build/release
  ../../tools/md_capture/md_stats.py data/okx-spot-* data/deribit-perp-*""",
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('sessions', type=Path, nargs='+', metavar='SESSION',
                        help='session directory containing meta/config.json and meta/index.json')
    args = parser.parse_args()
    failed = False
    for session in args.sessions:
        try:
            if not update_session(session):
                failed = True
        except (OSError, ValueError, KeyError, TypeError, OverflowError) as error:
            print(f'{session}: {error}', file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
