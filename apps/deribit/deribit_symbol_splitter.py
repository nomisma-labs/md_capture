#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Split a completed deribit spot or perpetual capture session by symbol."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.symbol_splitter import rpc_symbol, split_exchange


def record_symbol(market, document):
    return rpc_symbol(document)


if __name__ == '__main__':
    raise SystemExit(split_exchange('deribit', record_symbol))
