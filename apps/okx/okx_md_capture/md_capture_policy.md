# OKX Spot capture policy

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The OKX app creates one session per run. See the [app README](README.md#market-data-output).

## One container folder per session

A disconnect ends the run and the writer drains accepted records. A restart creates a fresh
folder even within the same hour. This example shows a gzip-enabled session following the
[shared MD capture policy](../../../docs/md_capture/md_capture_policy.md).

```text
data/
  okx-spot-20261202-135958-123/
    meta/
      config.json
      index.json
    20261202-13.dat.gz
    20261202-14.dat.gz
```

## Raw data and hourly files

The writer records JSON subscription responses, exchange errors and market updates in receive
order. Each line contains the receive timestamp in Unix microseconds, a space and the JSON
object. Literal CR and LF bytes become spaces. The subscriber handles `pong` as a heartbeat.

The filename `YYYYMMDD-HH.dat` uses the UTC receive hour of the record that opened the file.
Rollover moves forward only. For example, after a 14:00 record opens the 14:00 file,
a subsequent record stamped 13:59 stays in that file with its original timestamp.
With compression enabled, the writer streams the same records through a Boost.Iostreams gzip
compressor and uses the `.dat.gz` extension.

All subscribed symbols and channels share the same hourly files. Their configured values
are in `meta/config.json` under `md_subscriber.subscription`. The record count in the index
includes subscription responses, exchange errors and market updates.
