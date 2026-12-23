#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Collect market data from one or more sources concurrently.

Every capture app checks its selected profile and duration before recording.
If any check fails, no captures start. Config files are never edited.
"""

import argparse
from dataclasses import dataclass
from glob import escape
import json
from pathlib import Path
import re
import signal
import subprocess
import sys


apps = Path(__file__).resolve().parents[2] / 'apps'


def directory(value):
    path = Path(value).absolute()
    if not path.is_dir():
        raise argparse.ArgumentTypeError(f'not a directory: {path}')
    return path


def duration_seconds(value):
    match = re.fullmatch(r'([1-9][0-9]*)([mh])', value)
    if not match:
        raise argparse.ArgumentTypeError('expected a positive integer followed by m or h, e.g. 10m or 1h')
    return int(match[1]) * (60 if match[2] == 'm' else 3600)


@dataclass
class Capture:
    source: str
    command: list[str]
    config: dict
    splitter: Path

    @property
    def prefix(self):
        return Path(self.config['md_sink']['md_logger']['store']['folder_prefix'])

    def sessions(self):
        return set(self.prefix.parent.glob(escape(self.prefix.name) + '-*'))

    def split(self, previous):
        # The splitter replaces indexed files. Never guess which session to modify.
        matches = []
        for session in self.sessions() - previous:
            saved = session / 'meta/config.json'
            if not session.is_symlink() and saved.is_file() and json.loads(saved.read_bytes()) == self.config:
                matches.append(session)
        if len(matches) != 1:
            raise ValueError(f'expected one new matching session, found {len(matches)}')
        print(f'{self.source}: splitting {matches[0]}', flush=True)
        subprocess.run([sys.executable, self.splitter, matches[0]], check=True)


def prepare(source, genconfig, bin_dir, seconds, split):
    match = re.fullmatch(r'([a-z][a-z0-9_]*)_(spot|perp)', source)
    if source == 'binance_spot_sbe':
        venue, market = 'binance', 'spot'
    elif match:
        venue, market = match.groups()
    else:
        raise ValueError('expected a source such as okx_perp or deribit_spot')

    # Some venues use separate capture applications for each market.
    app = source if venue in ('lbank', 'mexc') or source == 'binance_spot_sbe' else venue
    name = app + '_md_capture'
    profile = genconfig / market / f'{name}.json'
    command = [str(bin_dir / name), '--config', str(profile), '--set', f'/app_control/exit_after_sec={seconds}']

    checked = subprocess.run([*command, '--check-config=view'], capture_output=True, text=True)
    if checked.returncode:
        raise ValueError(checked.stderr.strip() or f'{name} failed --check-config')
    config = json.loads(checked.stdout)
    subscriber = config['md_subscriber']
    if venue == 'okx':
        # Both OKX profiles use the same endpoint and have no market field.
        symbols = subscriber['subscription']['symbols']
        if any(s.upper().endswith('-SWAP') != (market == 'perp') for s in symbols):
            raise ValueError(f'OKX subscription does not match {source}: {symbols}')
    elif subscriber['market'] != source:
        raise ValueError(f"{profile} is for {subscriber['market']}")

    splitter = apps / venue / f'{venue}_symbol_splitter.py'
    if split and not splitter.is_file():
        raise ValueError('no symbol splitter available, use --split no')
    return Capture(source, command, config, splitter)


def record(captures):
    processes = []
    try:
        for capture in captures:
            processes.append(subprocess.Popen(capture.command, start_new_session=True))
        return [process.wait() for process in processes]
    finally:
        # Let the capture apps drain their writers if interrupted or a later launch fails.
        for process in processes:
            if process.poll() is None:
                process.send_signal(signal.SIGINT)
        for process in processes:
            process.wait()


def parse_args():
    parser = argparse.ArgumentParser(
        description=__doc__.strip(), formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=r"""For okx_perp the launcher runs <bin>/okx_md_capture with the profile
<genconfig>/perp/okx_md_capture.json. Relative log and data paths are
resolved from the working directory.

Examples from md_capture/build/release

  Check two profiles without connecting to the exchanges
    python3 ../../tools/md_capture/collect_md.py --bin bin --genconfig genconfig \
        --sources okx_perp deribit_spot --check-config

  Record for ten minutes and keep the original hourly files
    python3 ../../tools/md_capture/collect_md.py --bin bin --genconfig genconfig \
        --sources okx_spot okx_perp --duration 10m --split no

  Record for one hour and split the completed sessions by symbol
    python3 ../../tools/md_capture/collect_md.py --bin bin --genconfig genconfig \
        --sources okx_spot okx_perp deribit_spot deribit_perp \
                  coinbase_spot coinbase_perp crypto_com_spot crypto_com_perp \
                  htx_spot htx_perp""")
    required = parser.add_argument_group('required arguments')
    required.add_argument('--genconfig', type=directory, required=True, metavar='DIR',
                          help='Generated profile root containing spot/ and perp/ subdirectories.')
    required.add_argument('--bin', dest='bin_dir', type=directory, required=True, metavar='DIR',
                          help='Directory containing the capture executables.')
    required.add_argument('--sources', nargs='+', required=True, metavar='SOURCE',
                          help='Space-separated market names, e.g. okx_spot deribit_perp.')
    parser.add_argument('--duration', type=duration_seconds, default='1h', metavar='TIME',
                        help='Positive whole minutes or hours, e.g. 1m, 10m or 10h. Default 1h, maximum 24h.')
    parser.add_argument('--split', choices=('yes', 'no'), default='yes',
                        help='Replace hourly files with per-symbol files after capture (default yes). '
                             'Use no for sources without a splitter.')
    parser.add_argument('--check-config', action='store_true',
                        help='Validate all selected profiles and print output prefixes, then exit without recording.')
    args = parser.parse_args()
    if len(set(args.sources)) != len(args.sources):
        parser.error('duplicate source')
    return args


def main():
    args = parse_args()

    split = args.split == 'yes'
    captures = []
    for source in args.sources:
        try:
            capture = prepare(source, args.genconfig, args.bin_dir, args.duration, split)
            print(f'{source}: config OK, {args.duration}s, output prefix {capture.prefix}', flush=True)
            captures.append(capture)
        except (OSError, ValueError, KeyError, TypeError) as error:
            print(f'{source}: {error}', file=sys.stderr)
    if len(captures) != len(args.sources):
        print('Preflight failed. No captures started.', file=sys.stderr)
        return 1
    if args.check_config:
        return 0

    previous = {c.source: c.sessions() for c in captures} if split else {}
    print(f'Starting {len(captures)} captures', flush=True)
    results = record(captures)
    failed = False
    for capture, status in zip(captures, results):
        if status:
            print(f'{capture.source}: capture exited with status {status}', file=sys.stderr)
            failed = True
        elif split:
            try:
                capture.split(previous[capture.source])
            except (OSError, ValueError, subprocess.CalledProcessError) as error:
                print(f'{capture.source}: split failed: {error}', file=sys.stderr)
                failed = True
    return int(failed)


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, lambda signum, frame: sys.exit(128 + signum))
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
    except OSError as error:
        sys.exit(str(error))
