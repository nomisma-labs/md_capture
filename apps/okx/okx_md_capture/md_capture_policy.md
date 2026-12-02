# OKX Spot capture policy

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

This policy describes planned session output. The current application writes one configured
file. See the [app README](README.md#market-data-output).

## One container folder per session

A disconnect ends the run and the writer drains accepted records. A restart creates a fresh
folder even within the same hour. This example shows a gzip-enabled session following the
[shared MD capture policy](../../../docs/md_capture/md_capture_policy.md).

```text
data/
  okx-spot-20261202-135958-123/
    manifest.json
    20261202-13.dat.gz
    20261202-14.dat.gz
```

## Raw data and hourly files

The writer records JSON subscription responses, exchange errors and market updates in receive
order. Each line contains the receive timestamp in Unix microseconds, a space and the JSON
object. Literal CR and LF bytes become spaces. The subscriber handles `pong` as a heartbeat.

The filename `YYYYMMDD-HH.dat` uses the same UTC receive timestamp as the record.
Records on opposite sides of a UTC hour boundary go into separate files even when
the writer receives them in the same batch. Only hours with records produce files.
With compression enabled, the writer streams the same records through a Boost.Iostreams gzip
compressor and uses the `.dat.gz` extension.

All subscribed symbols and channels share the raw hourly stream.
