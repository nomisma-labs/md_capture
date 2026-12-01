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
  okx-20261201-135958-123/
    app.json
    env.json
    okx_md_capture.json
    20261201-13.dat.gz
    20261201-14.dat.gz
```

## Raw data and hourly files

The writer records JSON subscription responses, exchange errors and market updates in receive
order. Each line contains the steady-clock receive timestamp in microseconds, a space and the JSON
object. Literal CR and LF bytes become spaces. The subscriber handles `pong` as a heartbeat.

The UTC receive hour determines the filename `YYYYMMDD-HH.dat`. A record received at
13:59:59.999999 UTC and one at 14:00:00.000000 UTC go into the 13 and 14 files respectively,
even when the writer receives them in the same batch. Only hours with records produce files.
With compression enabled, the writer streams the same records through a Boost.Iostreams gzip
compressor and uses the `.dat.gz` extension.

All subscribed symbols and channels share the raw hourly stream.
