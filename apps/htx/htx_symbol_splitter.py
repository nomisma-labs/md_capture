#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Split a completed htx spot or perpetual capture session by symbol."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.symbol_splitter import split_exchange


def record_symbol(market, document):
    channel = document.get('ch') or document.get('subbed')
    if channel:
        prefix, symbol, feed = channel.split('.', 2)
        if prefix != 'market' or not symbol or feed not in ('bbo', 'depth.step0', 'trade.detail'):
            raise ValueError(f'invalid market channel: {channel!r}')
        return symbol
    return None


if __name__ == '__main__':
    raise SystemExit(split_exchange('htx', record_symbol))
