# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

import gzip
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

repo = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(repo))

from tools.md_capture import md_stats
from tools.md_capture.symbol_splitter import format_utc


class TimestampTest(unittest.TestCase):
    def test_text_profiles(self):
        # Each sample has a latest timestamp of 1.234 seconds after the epoch.
        samples = {
            'binance': '{"e":"trade","E":1234,"T":1230,"t":5678}',
            'bitflyer': '{"message":[{"exec_date":"1970-01-01T00:00:01.2340000Z"}]}',
            'bitget': '{"ts":1234,"data":[{"ts":"1230"}]}',
            'bybit': '{"topic":"publicTrade.BTCUSDT","ts":1234,"data":[{"T":1230}]}',
            'coinbase_spot': '{"type":"snapshot","time":"1970-01-01T00:00:01.234Z"}',
            'crypto_com': '{"result":{"channel":"book.update","data":[{"t":1234,"tt":1230}]}}',
            'deribit': '{"params":{"data":[{"timestamp":1234,"starbase_timestamp":5000},{"timestamp":1230}]}}',
            'gate': '{"event":"update","time_ms":1234,"result":{"create_time_ms":"1230.1"}}',
            'htx': '{"ts":1234,"tick":{"ts":1230,"data":[{"ts":1229}]}}',
            'hyperliquid': '{"channel":"trades","data":[{"time":1234},{"time":1229}]}',
            'kraken': '{"type":"snapshot","data":[{"timestamp":"1970-01-01T00:00:01.234000000Z"}]}',
            'kucoin': '{"P":1234000000,"d":{"M":1230000000}}',
            'lbank_spot': '{"trade":{"TS":"1970-01-01T08:00:01.230"},"TS":"1970-01-01T08:00:01.234"}',
            'lbank_perp': '{"ts":1234,"tps":{"t":"tick"},"data":{"t":1230}}',
            'mexc': '{"channel":"push.deal","ts":1234,"data":[{"t":1230}]}',
            'okx': '{"data":[{"ts":"1234"},{"ts":"1230"}]}',
            'upbit': '{"timestamp":1234,"trade_timestamp":1230}',
            'xt': '{"topic":"trade","data":{"t":1234}}',
        }
        samples['coinbase_perp'] = samples['deribit']
        for market, parse in md_stats.parsers.items():
            with self.subTest(market=market):
                key = market if market in samples else market.rsplit('_', 1)[0]
                self.assertEqual(parse(samples[key]), 1_234_000_000)
                with self.assertRaises(ValueError):
                    parse('{"unexpected":true}')

    def test_protocol_exceptions(self):
        with self.assertRaises(ValueError):
            md_stats.xt_spot('{"topic":"depth","data":{"i":101,"t":"bad"}}')
        self.assertEqual(md_stats.xt_spot('{"topic":"depth","data":{"i":101,"t":102}}'), 102_000_000)
        for market, text in [
            ('binance_spot', '{"u":1,"s":"BTCUSDT","b":"1","B":"1","a":"2","A":"2"}'),
            ('bitflyer_spot', '{"params":{"channel":"lightning_board_snapshot_BTC_JPY"}}'),
            ('coinbase_spot', '{"type":"snapshot","bids":[],"asks":[]}'),
            ('xt_spot', '{"topic":"depth","data":{"i":101,"t":101}}'),
        ]:
            with self.subTest(market=market):
                self.assertIs(md_stats.parsers[market](text), md_stats.Skip.no_timestamp)
        for market, text in [
            ('htx_perp', '{"status":"ok","subbed":"market.BTC-USDT.bbo","ts":1234}'),
            ('coinbase_spot', '{"type":"heartbeat","time":"1970-01-01T00:00:01Z"}'),
            ('crypto_com_spot', '{"id":1,"method":"subscribe","code":0,"channel":"book.BTC_USDT.50"}'),
            ('gate_perp', '{"time_ms":1234,"event":"subscribe"}'),
            ('lbank_perp', '{"data":{"op":"sub","code":200},"ts":1234}'),
        ]:
            with self.subTest(market=market):
                self.assertIs(md_stats.parsers[market](text), md_stats.Skip.control)


class StatsTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.session = Path(directory.name)
        meta = self.session / 'meta'
        meta.mkdir()
        self.index = meta / 'index.json'
        self.config = meta / 'config.json'
        self.config.write_text(json.dumps({'md_subscriber': {'subscription': {'symbols': ['BTC-USDT']}}}))
        self.files = []

    def add(self, name, records, **extra):
        raw = ''.join(f'{recv} {text}\n' for recv, text in records).encode()
        path = self.session / name
        path.write_bytes(gzip.compress(raw) if path.suffix == '.gz' else raw)
        self.files.append(dict(path=name, first_record_at=format_utc(records[0][0]),
                               last_record_at=format_utc(records[-1][0]), record_count=len(records),
                               size_bytes=len(raw), **extra))

    def run_tool(self):
        self.index.write_text(json.dumps({'files': self.files}))
        return subprocess.run([sys.executable, md_stats.__file__, self.session], capture_output=True, text=True)

    def entries(self):
        return json.loads(self.index.read_bytes())['files']

    def test_per_message_stats_and_split(self):
        self.add('a.dat.gz', [(1_000_000, '{"event":"subscribe"}'),
                              (1_050_000, '{"data":[{"ts":"1049"},{"ts":"1020"}]}'),
                              (1_100_000, '{"data":[{"ts":1097}]}'),
                              (2_000_000, '{"data":[{"ts":2001}]}')], stats={'old': True})
        result = self.run_tool()
        self.assertEqual(result.returncode, 0, result.stderr)
        entry, = self.entries()
        stats = entry.pop('stats')
        self.files[0].pop('stats')
        self.assertEqual(entry, self.files[0])
        self.assertEqual(stats, dict(skipped_control_count=1, skipped_no_timestamp_count=0,
                                     negative_latency_count=1, negative_latency_ratio=1 / 3,
                                     mean_latency_us=2000, stddev_latency_us=1000,
                                     updates_per_second=4, bytes_per_second=entry['size_bytes']))
        subprocess.run([sys.executable, repo / 'apps/okx/okx_symbol_splitter.py', self.session], check=True)
        split, = self.entries()
        self.assertNotIn('stats', split)
        self.assertEqual(split['record_count'], entry['record_count'])
        self.assertEqual(split['size_bytes'], entry['size_bytes'])
        self.files = [split]
        self.assertEqual(self.run_tool().returncode, 0)
        self.assertEqual(self.entries(), [dict(split, stats=stats)])

    def test_bad_file_does_not_block_other_entries(self):
        self.add('bad.dat', [(1, '{"ts":"0"}'), (2, '{"data":[{}]}')])
        self.add('missing.dat', [(1, '{"ts":"0"}')])
        self.files[-1]['first_record_at'] = None
        self.add('mismatch.dat', [(1, '{"ts":"0"}')])
        self.files[-1]['size_bytes'] += 1
        self.add('good.dat', [(1000, '{"ts":"1"}')], symbol='BTC-USDT')
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        for name in ['bad.dat', 'missing.dat', 'mismatch.dat']:
            self.assertIn(name, result.stderr)
        entries = self.entries()
        self.assertEqual(entries[:3], self.files[:3])
        stats = entries[-1]['stats']
        self.assertEqual(stats['mean_latency_us'], 0)
        self.assertEqual(stats['stddev_latency_us'], 0)
        self.assertIsNone(stats['updates_per_second'])
        self.assertIsNone(stats['bytes_per_second'])

    def test_no_nonnegative_samples(self):
        self.config.write_text('{"md_subscriber":{"market":"kraken_perp"}}')
        self.add('a.dat', [(1_000_000, '{"type":"snapshot"}')])
        self.add('b.dat', [(1_000_000, '{"timestamp":"1970-01-01T00:00:01.000000001Z"}')])
        self.assertEqual(self.run_tool().returncode, 0)
        untimed, negative = (entry['stats'] for entry in self.entries())
        self.assertEqual(untimed['skipped_no_timestamp_count'], 1)
        self.assertIsNone(untimed['negative_latency_ratio'])
        self.assertEqual(negative['negative_latency_ratio'], 1)
        for stats in (untimed, negative):
            self.assertIsNone(stats['mean_latency_us'])
            self.assertIsNone(stats['stddev_latency_us'])

    def test_skip_binary(self):
        self.files = [{'path': 'binary.dat'}]
        for market in ('mexc_spot', 'binance_spot_sbe'):
            self.config.write_text(json.dumps({'md_subscriber': {'market': market}}))
            result = self.run_tool()
            self.assertEqual(result.returncode, 0)
            self.assertIn(market, result.stdout)
            self.assertEqual(self.entries(), self.files)


if __name__ == '__main__':
    unittest.main()
