#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Split a completed OKX spot or perpetual capture session into indexed per-symbol files."""

import re
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture import symbol_splitter


def configured_symbols(config):
    if 'market' in config['md_subscriber']:
        raise ValueError('expected an OKX capture session')
    symbols = config['md_subscriber']['subscription']['symbols']
    if not isinstance(symbols, list) or not symbols:
        raise ValueError('expected a nonempty subscription.symbols array')
    normalized = {}
    for symbol in symbols:
        if not isinstance(symbol, str) or not re.fullmatch(r'[A-Za-z0-9]+-[A-Za-z0-9]+(?i:-swap)?', symbol):
            raise ValueError(f'invalid OKX symbol: {symbol!r}')
        symbol = symbol.upper()
        if symbol in normalized:
            raise ValueError(f'duplicate configured symbol: {symbol}')
        normalized[symbol] = None
    return normalized.keys()


def record_symbol(document):
    arg = document.get('arg', {})
    return arg.get('instId') if isinstance(arg, dict) else None


def split_session(session):
    symbol_splitter.split_session(session, 'okx', lambda config: (configured_symbols(config), record_symbol))


if __name__ == '__main__':
    raise SystemExit(symbol_splitter.splitter_cli('OKX', split_session))
