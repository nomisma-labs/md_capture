# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Verify the native catalog shapes, market filters and replacement on a successful fetch."""

from contextlib import redirect_stderr, redirect_stdout
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import runpy
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch


repo = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(repo))

from tools.md_capture import instrument_catalog


def venue_tool(venue):
    return runpy.run_path(str(repo / 'apps' / venue / f'{venue}_instruments.py'))


class InstrumentCatalogTest(unittest.TestCase):
    def test_rpc(self):
        spot = {'kind': 'spot', 'instrument_name': 'BTC_USDT'}
        swap = {'kind': 'future', 'settlement_period': 'perpetual', 'instrument_name': 'BTC-PERPETUAL', 'tick_size': 0.5}
        dated = {'kind': 'future', 'settlement_period': 'week', 'instrument_name': 'BTC-27DEC26'}
        document = {'jsonrpc': '2.0', 'result': [spot, dated, swap]}
        for market, row in [('spot', spot), ('perp', swap)]:
            self.assertEqual(instrument_catalog.rpc_instruments(market, document),
                             ({**document, 'result': [row]}, 1))
        with self.assertRaises(ValueError):
            instrument_catalog.rpc_instruments('perp', {'jsonrpc': '2.0', 'error': {'code': 1}})

    def test_coinbase(self):
        tool = venue_tool('coinbase')
        listed = {'id': 'BTC-USD', 'status': 'online', 'base_increment': '0.00000001'}
        self.assertEqual(tool['select']('spot', [listed, {'id': 'OLD-USD', 'status': 'delisted'}]), ([listed], 1))
        perp = {'kind': 'future', 'settlement_period': 'perpetual', 'instrument_name': 'BTC_USDC-PERPETUAL'}
        document = {'jsonrpc': '2.0', 'result': [perp]}
        self.assertEqual(tool['select']('perp', document), (document, 1))

    def test_crypto_com(self):
        select = venue_tool('crypto_com')['select']
        rows = [{'symbol': 'BTC_USDT', 'inst_type': 'CCY_PAIR'}, {'symbol': 'BTCUSD-PERP', 'inst_type': 'PERPETUAL_SWAP'},
                {'symbol': 'BTC-26DEC', 'inst_type': 'FUTURE'}]
        for market, row in [('spot', rows[0]), ('perp', rows[1])]:
            document, count = select(market, {'code': 0, 'result': {'data': rows}})
            self.assertEqual((document['result']['data'], count), ([row], 1))
        with self.assertRaises(ValueError):
            select('spot', {'code': 1})

    def test_htx(self):
        select = venue_tool('htx')['select']
        spot = {'sc': 'btcusdt', 'dn': 'BTC/USDT'}
        swap = {'contract_code': 'BTC-USDT', 'business_type': 'swap'}
        for market, rows in [('spot', [spot]), ('perp', [swap, {'business_type': 'futures'}])]:
            document, count = select(market, {'status': 'ok', 'data': rows})
            self.assertEqual((document['data'], count), ([rows[0]], 1))
        with self.assertRaises(ValueError):
            select('perp', {'status': 'error', 'err-msg': 'request rejected'})

    def test_failed_fetch_preserves_previous_catalog(self):
        tool = venue_tool('crypto_com')
        previous_directory = Path.cwd()
        good = {'code': 0, 'result': {'data': [{'symbol': 'BTC_USDT', 'inst_type': 'CCY_PAIR'}]}}
        with TemporaryDirectory() as directory:
            try:
                os.chdir(directory)
                with patch.object(sys, 'argv', ['crypto_com_instruments.py', 'spot']), redirect_stdout(StringIO()), redirect_stderr(StringIO()):
                    for reply, expected in ((good, 0), ({'code': 1}, 1), ({'code': 0, 'result': {'data': []}}, 1)):
                        with patch.object(instrument_catalog, 'urlopen', return_value=BytesIO(json.dumps(reply).encode())):
                            self.assertEqual(instrument_catalog.fetch_catalog('crypto_com', tool['urls'], tool['select']), expected)
                        self.assertEqual(json.loads(Path('spot.json').read_bytes()), good)
            finally:
                os.chdir(previous_directory)


if __name__ == '__main__':
    unittest.main()
