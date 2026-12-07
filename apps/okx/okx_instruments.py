#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Fetch a public OKX instrument list and save the full JSON response in the current directory."""

import argparse
from http.client import HTTPException
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from urllib.request import Request, urlopen


def main():
    instrument_types = {'spot': 'SPOT', 'perp': 'SWAP'}
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('instrument_type', choices=instrument_types, help='writes spot.json or perp.json')
    args = parser.parse_args()

    output = Path(f'{args.instrument_type}.json')
    url = 'https://www.okx.com/api/v5/public/instruments?instType=' + instrument_types[args.instrument_type]
    request = Request(url, headers={'Accept': 'application/json', 'User-Agent': 'nomisma/okx_instruments'})
    try:
        with urlopen(request, timeout=30) as response:
            document = json.load(response)
        if not isinstance(document, dict) or 'code' not in document:
            raise ValueError('invalid OKX response')
        if document['code'] != '0':
            raise ValueError(f"OKX error {document['code']}: {document.get('msg', '')}")
        if not isinstance(document.get('data'), list):
            raise ValueError('expected an OKX data array')

        with TemporaryDirectory(dir=output.parent) as tmp:
            staged = Path(tmp) / output.name
            with staged.open('w', encoding='utf-8') as stream:
                json.dump(document, stream, indent=2, ensure_ascii=False)
                stream.write('\n')
            staged.replace(output)
    except (OSError, HTTPException, ValueError) as error:
        print(f'{output}: {error}', file=sys.stderr)
        return 1

    print(f"Wrote {len(document['data'])} instruments to {output}")
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
