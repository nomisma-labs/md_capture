#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Fetch the public deribit spot or perpetual instrument catalog."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture.instrument_catalog import fetch_catalog, rpc_instruments


base_url = 'https://www.deribit.com/api/v2/public/get_instruments?currency=any&expired=false&kind='
urls = {'spot': base_url + 'spot', 'perp': base_url + 'future'}


if __name__ == '__main__':
    raise SystemExit(fetch_catalog('deribit', urls, rpc_instruments))
