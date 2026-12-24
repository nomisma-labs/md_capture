# Capture applications

Run one profile per process. A single executable can capture both markets when the subscription and connection lifecycle allow it. LBank uses separate protocols for spot and perpetuals. MEXC spot and Binance spot SBE use a binary logger.

| Exchange | Capture app | Profiles | Instrument and splitting tools |
| --- | --- | --- | --- |
| Binance | [binance_md_capture](binance/binance_md_capture/README.md) | Spot and USDⓈ-M perpetuals | — |
| Binance SBE | [binance_spot_sbe_md_capture](binance/binance_spot_sbe_md_capture/README.md) | Spot with API key | — |
| bitFlyer | [bitflyer_md_capture](bitflyer/bitflyer_md_capture/README.md) | Spot | — |
| Bitget | [bitget_md_capture](bitget/bitget_md_capture/README.md) | Spot and perpetuals | — |
| Bybit | [bybit_md_capture](bybit/bybit_md_capture/README.md) | Spot and perpetuals | — |
| Coinbase | [coinbase_md_capture](coinbase/coinbase_md_capture/README.md) | Spot and perpetuals | [Instruments][coinbase-instruments] · [Symbol splitter][coinbase-splitter] |
| Crypto.com | [crypto_com_md_capture](crypto_com/crypto_com_md_capture/README.md) | Spot and perpetuals | [Instruments][crypto-com-instruments] · [Symbol splitter][crypto-com-splitter] |
| Deribit | [deribit_md_capture](deribit/deribit_md_capture/README.md) | Spot and perpetuals | [Instruments][deribit-instruments] · [Symbol splitter][deribit-splitter] |
| Gate | [gate_md_capture](gate/gate_md_capture/README.md) | Spot and perpetuals | — |
| HTX | [htx_md_capture](htx/htx_md_capture/README.md) | Spot and perpetuals | [Instruments][htx-instruments] · [Symbol splitter][htx-splitter] |
| Hyperliquid | [hyperliquid_md_capture](hyperliquid/hyperliquid_md_capture/README.md) | Spot and perpetuals | — |
| Kraken | [kraken_md_capture](kraken/kraken_md_capture/README.md) | Spot and perpetuals | — |
| KuCoin | [kucoin_md_capture](kucoin/kucoin_md_capture/README.md) | Spot and perpetuals | — |
| LBank | [lbank_spot_md_capture](lbank/lbank_spot_md_capture/README.md) | Spot | — |
| LBank | [lbank_perp_md_capture](lbank/lbank_perp_md_capture/README.md) | Perpetuals | — |
| MEXC | [mexc_spot_md_capture](mexc/mexc_spot_md_capture/README.md) | Spot Protobuf | — |
| MEXC | [mexc_perp_md_capture](mexc/mexc_perp_md_capture/README.md) | Perpetuals | — |
| OKX | [okx_md_capture](okx/okx_md_capture/README.md) | Spot and perpetuals | [Instruments][okx-instruments] · [Symbol splitter][okx-splitter] |
| Upbit | [upbit_md_capture](upbit/upbit_md_capture/README.md) | Spot | — |
| XT | [xt_md_capture](xt/xt_md_capture/README.md) | Spot and perpetuals | — |

Each app defines its top-level configuration, assembly and relay in `main.cpp`. Its `md_subscriber_config.h` defines and validates the connection and subscription config. Its `md_subscriber.h` implements the exchange’s subscription and heartbeat protocol. The apps use the application lifecycle, Asio service and asynchronous MD sink. Connection and storage failures stop the process. Ctrl-C drains the writer and closes the session index.

## Configuration and output

Each generated profile supplies a WebSocket URL, symbols and distinct log and data destinations. To use another access point, edit `md_subscriber.connection.endpoint` in the profile or override it for one run. From the build directory, preview the effective configuration with

```sh
bin/coinbase_md_capture --config genconfig/spot/coinbase_md_capture.json \
    --set /md_subscriber/connection/endpoint=wss://feed.example.org/ws --check-config=view
```

The profile directory is `genconfig/spot` or `genconfig/perp`. Run from the build directory to keep relative paths there. For example, to record 60 seconds of Binance perpetuals, run

```sh
bin/binance_md_capture --config genconfig/perp/binance_md_capture.json \
    --set /app_control/exit_after_sec=60
```

The `md_subscriber.market` field identifies the market. The connection uses the explicit `wss://` endpoint. Choose any of `ticker`, `trade` and `depth` in `md_subscriber.subscription.channels`. The app guides list the corresponding wire channels. OKX uses its native channel names and distinguishes markets by instrument ID.

Each session contains the effective configuration in `meta/config.json`, UTC-hour segments and `meta/index.json`. Use the reader that matches the feed.

- Text captures contain the receive time in Unix microseconds, a space, the exchange JSON and a newline. Upbit delivers JSON in binary WebSocket frames. HTX and XT use compression. These feeds produce text after decoding. Inspect them with [read_capture.py](../tools/md_capture/read_capture.py).
- MEXC spot and Binance spot SBE store the entire message in [length-prefixed binary records](../docs/md_capture/binary_capture.md), including any JSON control replies. Inspect them with [read_bin_capture.py](../tools/md_capture/read_bin_capture.py).

## Collect several markets together

Pass the generated configuration root and the executable directory to
[collect_md.py](../tools/md_capture/collect_md.py). Both paths are required
and can be relative to your working directory. For example, from a build directory, run

```sh
python3 ../../tools/md_capture/collect_md.py --genconfig genconfig --bin bin \
    --sources okx_spot okx_perp deribit_spot --duration 10m
```

For `okx_perp`, this runs `bin/okx_md_capture` with
`--config genconfig/perp/okx_md_capture.json`. Relative log and data paths
still resolve from the working directory.

The launcher checks every selected profile before starting any capture. Append
`--check-config` to stop after these checks. The duration defaults to `1h` and
accepts whole minutes or hours. It overrides `/app_control/exit_after_sec` for
this run. The config files stay unchanged.

The apps run concurrently. Once they finish, the launcher splits each successful
session in place using the exchange's splitter. Use `--split no` to keep the
original files or to record markets without a splitter.

## Split a completed session

For exchanges with a splitter listed above, pass the session directory to that tool. It replaces the original hourly files with per-symbol files, updates the index and preserves raw record bytes, receive order and compression. Records carrying a symbol go to that instrument. Session-wide messages go to every configured symbol. Index entries count the full uncompressed record bytes. Rerunning the splitter resumes an interrupted publication or leaves a completed split intact.

## Calculate file statistics

Run [md_stats.py](../tools/md_capture/md_stats.py) on one or more completed text sessions before or after splitting. From `build/release` run

```sh
../../tools/md_capture/md_stats.py data/okx-spot-* data/deribit-perp-*
```

Each run replaces only `stats` in each successfully processed file entry in `meta/index.json`. Splitting creates new entries with fresh record counts and byte sizes. Rerun the tool to calculate their statistics.

Latency is receive time minus the latest exchange timestamp in each message. The negative fraction uses all timed messages. The mean and population standard deviation use nonnegative samples in microseconds. Control messages and known untimed updates have separate skip counts. Rates use all indexed records and uncompressed bytes over the interval between the first and last receive times. Undefined values appear as `null`.

Binary sessions are skipped. A file error leaves that entry unchanged. Processing continues and the command returns a nonzero status.

See the [capture reference design][capture-design] for the storage and replay contracts.

[coinbase-instruments]: coinbase/coinbase_instruments.py
[coinbase-splitter]: coinbase/coinbase_symbol_splitter.py
[crypto-com-instruments]: crypto_com/crypto_com_instruments.py
[crypto-com-splitter]: crypto_com/crypto_com_symbol_splitter.py
[deribit-instruments]: deribit/deribit_instruments.py
[deribit-splitter]: deribit/deribit_symbol_splitter.py
[htx-instruments]: htx/htx_instruments.py
[htx-splitter]: htx/htx_symbol_splitter.py
[okx-instruments]: okx/okx_instruments.py
[okx-splitter]: okx/okx_symbol_splitter.py
[capture-design]: ../docs/md_capture/md_capture_reference_design.md
