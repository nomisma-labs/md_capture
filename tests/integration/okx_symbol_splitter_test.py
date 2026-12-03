# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

import gzip
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


splitter = Path(__file__).resolve().parents[2] / 'tools/md_capture/okx_symbol_splitter.py'
btc = b'3000000 {"arg":{"instId":"BTC-USDT"},"data":[{"px":1.2000}]}\n'
eth = b'2000000 {"event":"subscribe","arg":{"instId":"ETH-USDT"}}\n'
notice = '1000000 { "event":"notice", "msg":"café" }\n'.encode()


class SplitterTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.session = Path(directory.name)
        meta = self.session / 'meta'
        meta.mkdir()
        (meta / 'config.json').write_text(json.dumps({'md_subscriber': {
            'subscription': {'symbols': ['btc-usdt', 'ETH-USDT']}}}))
        self.index = meta / 'index.json'
        self.files = []

    def source(self, name, lines):
        data = b''.join(lines)
        path = self.session / name
        path.write_bytes(gzip.compress(data) if path.suffix == '.gz' else data)
        def timestamp(line):
            seconds = int(line.split(b' ', 1)[0]) // 1_000_000
            return f'1970-01-01 00:00:{seconds:02d}.000000Z'
        self.files.append(dict(path=name, first_record_at=timestamp(lines[0]), last_record_at=timestamp(lines[-1]),
                               record_count=len(lines), size_bytes=len(data)))
        self.index.write_text(json.dumps({'files': self.files}))
        return path

    def split(self):
        return subprocess.run([sys.executable, splitter, self.session], capture_output=True, text=True)

    def test_split_and_rerun(self):
        global_error = b'4000000 {"event":"error","arg":{"instId":""}}\n'
        first = self.source('feed-19700101-00.dat.gz', [btc, global_error, eth, notice])
        second = self.source('feed-19700101-01.dat', [eth])
        unrelated = self.session / 'other.dat'
        unrelated.write_bytes(b'untouched')
        result = self.split()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse(first.exists())
        self.assertFalse(second.exists())
        self.assertEqual(unrelated.read_bytes(), b'untouched')
        files = json.loads(self.index.read_bytes())['files']
        expected = [('BTC-USDT', first, [btc, global_error, notice]), ('ETH-USDT', first, [global_error, eth, notice]),
                    ('ETH-USDT', second, [eth])]
        self.assertEqual(len(files), len(expected))
        for entry, (symbol, source, lines) in zip(files, expected):
            self.assertEqual(entry['symbol'], symbol)
            self.assertEqual(entry['path'], f'{symbol}-{source.name}')
            data = (self.session / entry['path']).read_bytes()
            self.assertEqual(gzip.decompress(data) if source.suffix == '.gz' else data, b''.join(lines))
            self.assertEqual(entry['record_count'], len(lines))
            self.assertEqual(entry['size_bytes'], sum(map(len, lines)))
        self.assertEqual(files[0]['first_record_at'], '1970-01-01 00:00:03.000000Z')
        self.assertEqual(files[0]['last_record_at'], '1970-01-01 00:00:01.000000Z')
        snapshot = self.index.read_bytes()
        self.assertEqual(self.split().returncode, 0)
        self.assertEqual(self.index.read_bytes(), snapshot)

    def test_failure_preserves_all_sources_and_index(self):
        first = self.source('19700101-00.dat', [btc])
        for reason in ('unknown symbol', 'malformed record', 'open entry', 'collision'):
            with self.subTest(reason=reason):
                lines = {'unknown symbol': [btc.replace(b'BTC-USDT', b'NEW-USDT')],
                         'malformed record': [b'3000000 {\n']}.get(reason, [eth])
                self.files = self.files[:1]
                second = self.source('19700101-01.dat.gz', lines)
                if reason == 'open entry':
                    self.files[-1]['record_count'] = None
                    self.index.write_text(json.dumps({'files': self.files}))
                if reason == 'collision':
                    collision = self.session / f'ETH-USDT-{second.name}'
                    collision.write_bytes(b'existing file')
                snapshot = self.index.read_bytes()
                self.assertNotEqual(self.split().returncode, 0)
                self.assertEqual(self.index.read_bytes(), snapshot)
                self.assertEqual(first.read_bytes(), btc)
                self.assertEqual(gzip.decompress(second.read_bytes()), b''.join(lines))
                self.assertFalse((self.session / f'BTC-USDT-{first.name}').exists())
                if reason == 'collision':
                    self.assertEqual(collision.read_bytes(), b'existing file')

    def test_resume_interrupted_publication(self):
        original = self.source('19700101-00.dat', [btc, notice])
        with patch.object(sys, 'path', [str(splitter.parent), *sys.path]):
            split_session = runpy.run_path(str(splitter))['split_session']
        # Interrupt once after linking the outputs, then again after replacing the index.
        with patch.object(Path, 'replace', side_effect=OSError('replace interrupted')):
            with self.assertRaisesRegex(OSError, 'replace interrupted'):
                split_session(self.session)
        self.assertEqual(json.loads(self.index.read_bytes())['files'], self.files)
        with patch.object(Path, 'unlink', side_effect=OSError('cleanup interrupted')):
            with self.assertRaisesRegex(OSError, 'cleanup interrupted'):
                split_session(self.session)
        files = json.loads(self.index.read_bytes())['files']
        self.assertEqual([e['symbol'] for e in files], ['BTC-USDT', 'ETH-USDT'])
        self.assertTrue(original.is_file())
        result = self.split()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse(original.exists())
        self.assertEqual((self.session / files[0]['path']).read_bytes(), btc + notice)
        self.assertEqual((self.session / files[1]['path']).read_bytes(), notice)
        self.assertEqual({p.name for p in self.index.parent.iterdir()}, {'config.json', 'index.json'})


if __name__ == '__main__':
    unittest.main()
