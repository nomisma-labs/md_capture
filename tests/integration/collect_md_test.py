# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Exercise capture orchestration without network access or real-time waits."""

import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


launcher = Path(__file__).resolve().parents[2] / 'tools/md_capture/collect_md.py'
client = r'''#!/usr/bin/env python3
import json, os, sys, time
from pathlib import Path

assert sys.argv[1] == '--config'
profile = Path(sys.argv[2])
market = profile.parent.name
assert profile == Path.cwd() / 'generated profiles' / market / 'okx_md_capture.json'
assert profile.read_text() == market
symbol = 'BTC-USDT-SWAP' if market == 'perp' else 'BTC-USDT'
assert sys.argv[3:5] == ['--set', '/app_control/exit_after_sec=' + os.environ['EXPECTED_SECONDS']]
config = {'md_subscriber': {'subscription': {'symbols': [symbol]}},
          'md_sink': {'md_logger': {'store': {'folder_prefix': market}}}}
if sys.argv[5:] == ['--check-config=view']:
    Path(market + '.checked').touch()
    print(json.dumps(config))
    sys.exit(int(os.getenv('BAD_CONFIG') == market))
assert len(sys.argv) == 5
assert Path('spot.checked').exists() and Path('perp.checked').exists()
session = Path(market + '-new')
meta = session / 'meta'
meta.mkdir(parents=True)
# Both clients must start before either one is waited on.
other = Path('perp-new' if market == 'spot' else 'spot-new')
for _ in range(200):
    if other.exists():
        break
    time.sleep(.01)
assert other.exists()
line = '1000000 ' + json.dumps({'arg': {'instId': symbol}}) + '\n'
(session / 'capture.dat').write_text(line)
(meta / 'config.json').write_text(json.dumps(config))
(meta / 'index.json').write_text(json.dumps({'files': [{'path': 'capture.dat', 'last_record_at': 'closed',
                                                        'record_count': 1, 'size_bytes': len(line)}]}))
sys.exit(int(os.getenv('FAIL_CAPTURE') == market))
'''


class CollectionTest(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.bin_dir = self.root / 'capture apps'
        self.bin_dir.mkdir()
        executable = self.bin_dir / 'okx_md_capture'
        executable.write_text(client)
        executable.chmod(0o755)
        self.profiles = self.root / 'generated profiles'
        for market in ('spot', 'perp'):
            (self.profiles / market).mkdir(parents=True)
            (self.profiles / market / 'okx_md_capture.json').write_text(market)

    def invoke(self, *args, seconds=3600, **extra):
        env = dict(os.environ, NOM_CONFIG_DIR='unused', EXPECTED_SECONDS=str(seconds), **extra)
        command = [sys.executable, launcher, '--genconfig', self.profiles.name, '--bin', self.bin_dir,
                   '--sources', 'okx_spot', 'okx_perp', *args]
        return subprocess.run(command, cwd=self.root, env=env, capture_output=True, text=True, timeout=10)

    def test_required_directories(self):
        for option, folder, missing in [('--bin', self.bin_dir, '--genconfig'), ('--genconfig', self.profiles, '--bin')]:
            result = subprocess.run([sys.executable, launcher, option, folder, '--sources', 'okx_spot'],
                                    cwd=self.root, capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertIn(missing, result.stderr.splitlines()[-1])
        self.assertEqual(self.invoke('--bin', 'missing').returncode, 2)
        self.assertEqual(self.invoke('--genconfig', 'missing').returncode, 2)

    def test_help_without_arguments(self):
        result = subprocess.run([sys.executable, launcher, '--help'], cwd=self.root, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('--bin bin --genconfig genconfig', result.stdout)
        self.assertIn('--sources okx_perp deribit_spot --check-config', result.stdout)

    def test_check_config_only(self):
        result = self.invoke('--check-config')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((self.root / 'spot.checked').exists())
        self.assertTrue((self.root / 'perp.checked').exists())
        self.assertFalse(list(self.root.glob('*-new')))

    def test_defaults_and_session_selection(self):
        previous = self.root / 'spot-previous/meta'
        previous.mkdir(parents=True)
        (previous / 'config.json').write_text('unrelated')
        result = self.invoke()
        self.assertEqual(result.returncode, 0, result.stderr)
        for market, symbol in [('spot', 'BTC-USDT'), ('perp', 'BTC-USDT-SWAP')]:
            files = json.loads((self.root / f'{market}-new/meta/index.json').read_bytes())['files']
            self.assertEqual([entry['symbol'] for entry in files], [symbol])
        self.assertEqual((previous / 'config.json').read_text(), 'unrelated')

    def test_failed_check_prevents_all_captures(self):
        result = self.invoke(BAD_CONFIG='spot')
        self.assertNotEqual(result.returncode, 0)
        self.assertTrue((self.root / 'perp.checked').exists())
        self.assertFalse(list(self.root.glob('*-new')))

    def test_minutes_without_split(self):
        result = self.invoke('--duration', '10m', '--split', 'no', seconds=600)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(list(self.root.glob('*-new/capture.dat'))), 2)

    def test_split_only_successful_sessions(self):
        result = self.invoke('--duration', '10h', seconds=36000, FAIL_CAPTURE='perp')
        self.assertNotEqual(result.returncode, 0)
        self.assertTrue((self.root / 'perp-new/capture.dat').exists())
        self.assertTrue((self.root / 'spot-new/BTC-USDT-capture.dat').exists())

    def test_invalid_arguments(self):
        for args in [('--duration', '1.5h'), ('--duration', '0m'), ('--duration', '1s'), ('--split', 'maybe')]:
            self.assertEqual(self.invoke(*args).returncode, 2)
        self.assertFalse(list(self.root.glob('*.checked')))


if __name__ == '__main__':
    unittest.main()
