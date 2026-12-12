#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Fetch the public htx spot or perpetual instrument catalog."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.instrument_catalog import fetch_catalog, select_rows


urls = {
    'spot': 'https://api.huobi.pro/v2/settings/common/symbols',
    'perp': 'https://api.hbdm.com/linear-swap-api/v1/swap_contract_info',
}


def select(market, document):
    if document.get('status') != 'ok':
        raise ValueError(f"HTX error: {document.get('err-msg', document.get('status'))}")
    if market == 'spot':
        rows = select_rows(document['data'], 'sc', lambda row: True)
    else:
        rows = select_rows(document['data'], 'contract_code', lambda row: row['business_type'] == 'swap')
    return {**document, 'data': rows}, len(rows)


if __name__ == '__main__':
    raise SystemExit(fetch_catalog('htx', urls, select))
