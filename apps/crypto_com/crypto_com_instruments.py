#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Fetch the public crypto_com spot or perpetual instrument catalog."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.instrument_catalog import fetch_catalog, select_rows


urls = dict.fromkeys(('spot', 'perp'), 'https://api.crypto.com/exchange/v1/public/get-instruments')


def select(market, document):
    if document.get('code') != 0:
        raise ValueError(f"Crypto.com error: {document.get('message', document.get('code'))}")
    kind = 'CCY_PAIR' if market == 'spot' else 'PERPETUAL_SWAP'
    result = document['result']
    rows = select_rows(result['data'], 'symbol', lambda row: row['inst_type'] == kind)
    return {**document, 'result': {**result, 'data': rows}}, len(rows)


if __name__ == '__main__':
    raise SystemExit(fetch_catalog('crypto_com', urls, select))
