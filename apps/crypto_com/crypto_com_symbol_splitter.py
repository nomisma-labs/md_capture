#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Split a completed crypto_com spot or perpetual capture session by symbol."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.symbol_splitter import split_exchange


def record_symbol(market, document):
    result = document.get('result')
    if result is None:
        result = {}
    if not isinstance(result, dict):
        raise ValueError('expected a Crypto.com result object')
    if result.get('instrument_name'):
        return result['instrument_name']
    topic = result.get('subscription') or document.get('channel')
    if topic:
        name, separator, rest = topic.partition('.')
        if name == 'book':
            symbol, depth = rest.rsplit('.', 1)
            if symbol and depth.isdecimal():
                return symbol
        elif name in ('trade', 'ticker') and separator and rest:
            return rest
        raise ValueError(f'invalid subscription channel: {topic!r}')
    if 'data' in result:
        raise ValueError('market data without an instrument or subscription')
    return None


if __name__ == '__main__':
    raise SystemExit(split_exchange('crypto_com', record_symbol))
