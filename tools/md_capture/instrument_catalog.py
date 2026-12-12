# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Fetch and atomically publish one market's instrument catalog."""

import argparse
from http.client import HTTPException
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from urllib.request import Request, urlopen


def select_rows(rows, symbol_key, include):
    if not isinstance(rows, list):
        raise ValueError('expected an instrument array')
    selected = []
    for row in rows:
        if not isinstance(row, dict):
            raise ValueError('expected an instrument object')
        if include(row):
            symbol = row[symbol_key]
            if not isinstance(symbol, str) or not symbol:
                raise ValueError(f'invalid {symbol_key}: {symbol!r}')
            selected.append(row)
    return selected


def rpc_instruments(market, document):
    if document.get('jsonrpc') != '2.0' or 'error' in document:
        raise ValueError(f"invalid instrument response: {document.get('error', 'expected JSON-RPC 2.0')}")
    def includes(row):
        if market == 'spot':
            return row['kind'] == 'spot'
        return row['kind'] == 'future' and row['settlement_period'] == 'perpetual'
    rows = select_rows(document['result'], 'instrument_name', includes)
    return {**document, 'result': rows}, len(rows)


def fetch_catalog(venue, urls, select):
    parser = argparse.ArgumentParser(description=f'Fetch the public {venue} instrument catalog.')
    parser.add_argument('instrument_type', choices=('spot', 'perp'), help='writes spot.json or perp.json')
    market = parser.parse_args().instrument_type
    output = Path(f'{market}.json')
    request = Request(urls[market], headers={'Accept': 'application/json', 'User-Agent': f'nomisma/{venue}_instruments'})
    try:
        with urlopen(request, timeout=30) as response:
            document, count = select(market, json.load(response))
        if not count:
            raise ValueError(f'no {market} instruments in response')
        with TemporaryDirectory(dir=output.parent) as directory:
            staged = Path(directory) / output.name
            with staged.open('w', encoding='utf-8') as stream:
                json.dump(document, stream, indent=2, ensure_ascii=False)
                stream.write('\n')
            staged.replace(output)
    except (AttributeError, KeyError, TypeError, OSError, HTTPException, ValueError) as error:
        print(f'{output}: {error}', file=sys.stderr)
        return 1
    print(f'Wrote {count} instruments to {output}')
    return 0
