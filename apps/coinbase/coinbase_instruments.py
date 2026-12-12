#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Fetch the public coinbase spot or perpetual instrument catalog."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.instrument_catalog import fetch_catalog, rpc_instruments, select_rows


urls = {
    'spot': 'https://api.exchange.coinbase.com/products',
    'perp': 'https://drb.coinbase.com/api/v2/public/get_instruments?currency=any&kind=future&expired=false',
}


def select(market, document):
    if market == 'perp':
        return rpc_instruments(market, document)
    # The Exchange REST catalog also retains products removed from the public feed.
    rows = select_rows(document, 'id', lambda row: row.get('type', 'spot') == 'spot' and row['status'] != 'delisted')
    return rows, len(rows)


if __name__ == '__main__':
    raise SystemExit(fetch_catalog('coinbase', urls, select))
