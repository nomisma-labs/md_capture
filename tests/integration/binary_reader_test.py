# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Check binary frame boundaries and recovery of damaged sessions."""

import base64
import gzip
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.md_capture import read_bin_capture


def main():
    payload = b'NMD1\x00\xff \r\n'
    record = struct.pack('<4sqI', b'NMD1', -12, len(payload)) + payload
    with TemporaryDirectory() as directory:
        path = Path(directory) / 'capture.dat.gz'
        for tail in (record[:12], record[:-1], b'BAD!' + record[4:],
                     struct.pack('<4sqI', b'NMD1', 42, 2 ** 32 - 1)):
            path.write_bytes(gzip.compress(record + tail))
            try:
                list(read_bin_capture.read_records(path))
            except ValueError as error:
                assert f'byte {len(record)}:' in str(error)
            else:
                raise AssertionError(f'accepted damaged record {tail!r}')
            assert list(read_bin_capture.read_records(path, recover=True)) == [(-12, payload)]
        path.write_bytes(gzip.compress(record))
        result = subprocess.run([sys.executable, read_bin_capture.__file__, path],
                                capture_output=True, check=True, text=True)
        parsed = json.loads(result.stdout)
        assert parsed['received_us'] == -12 and base64.b64decode(parsed['data_base64']) == payload


if __name__ == '__main__':
    main()
