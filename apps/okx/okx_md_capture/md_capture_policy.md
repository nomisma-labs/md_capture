# OKX capture policy

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The OKX app creates one session per run. See the [app README][market-data-output].

## One container folder per session

A disconnect ends the run and the writer drains accepted records. A restart creates a fresh
folder even within the same hour. This example shows a gzip-enabled session following the
[shared session storage policy][shared-session-storage-policy].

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

## Splitting a completed session

For a spot or perpetual session, run `python3 apps/okx/okx_symbol_splitter.py SESSION_FOLDER` from the repository root.
The splitter accepts spot IDs such as `BTC-USDT` and perpetual IDs such as `BTC-USDT-SWAP`.
For each indexed source, the tool routes records by `arg.instId` and copies records without
an instrument to every configured symbol. It creates files only for symbols that receive records.
For example, ETH-USDT records from `20261202-13.dat.gz` go to `ETH-USDT-20261202-13.dat.gz`.
Each output retains the source compression, original record bytes and arrival order.

The tool replaces `meta/index.json` with entries containing the symbol, output path and
per-file statistics, then removes the indexed originals. Rerunning the command finishes
an interrupted publication. An unconfigured instrument or an open index entry stops the split.

[market-data-output]: README.md#market-data-output
[shared-session-storage-policy]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_session_store.md
