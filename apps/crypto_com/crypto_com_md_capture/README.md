# Crypto.com market-data capture

`crypto_com_md_capture` captures one Crypto.com market per process. Run both configurations in separate processes to capture spot and perpetuals concurrently.

| Market | Example symbols | WebSocket endpoint | Ticker, trade and depth channels |
| --- | --- | --- | --- |
| `crypto_com_spot` | `BTC_USDT`, `ETH_USDT` | `wss://stream.crypto.com/exchange/v1/market` | `ticker`, `trade`, `depth` |
| `crypto_com_perp` | `BTCUSD-PERP`, `ETHUSD-PERP` | `wss://stream.crypto.com/exchange/v1/market` | `ticker`, `trade`, `depth` |

The `depth` channel requests `book.<instrument>.50` with `SNAPSHOT_AND_UPDATE` at 10 ms. The capture preserves both `book` snapshots and `book.update` deltas. Each delta's `pu` refers to the preceding book sequence `u` for the same instrument.

The client waits one second after connecting, then subscribes to up to 100 symbol/channel pairs in one request. It echoes each `public/heartbeat` ID in `public/respond-heartbeat`.

Set `md_subscriber.connection.endpoint` to the full `wss://` URL. The spot and perpetual profiles inherit the same URL from the [standalone config][config].

## Run

Build from the repository root with `cmake --preset release` and `cmake --build --preset release`. From `build/release`, run either generated configuration.

```sh
bin/crypto_com_md_capture --config genconfig/spot/crypto_com_md_capture.json
bin/crypto_com_md_capture --config genconfig/perp/crypto_com_md_capture.json
```

Each example runs for 600 seconds and writes an indexed gzip session under `data/crypto_com-spot-*` or `data/crypto_com-perp-*`. Use `--check-config` to inspect a profile. The [profile definitions][jcfg] select the instruments and output paths.

## Discover and split

From the repository root, run the instrument tool with `spot` or `perp`. It writes `spot.json` or `perp.json` in the current directory. Pass the completed session directory to the splitter.

```sh
python3 apps/crypto_com/crypto_com_instruments.py spot
python3 apps/crypto_com/crypto_com_symbol_splitter.py "$session"
```

The instrument tool selects `CCY_PAIR` or `PERPETUAL_SWAP` from `public/get-instruments` and retains the full instrument records under `result.data`. Updates carry `result.instrument_name`. The splitter can also route a subscription topic such as `book.BTC_USDT.50`, including channel-specific acknowledgements. The [capture applications guide][apps] describes session-wide records, file replacement, and replay.

[Crypto.com market WebSocket API][crypto-com-ws] and [public instrument catalog][public-instrument-catalog].

[jcfg]: config/crypto_com_md_capture_jcfg.json
[config]: config/crypto_com_md_capture.json
[apps]: ../../README.md
[crypto-com-ws]: https://exchange-developer.crypto.com/exchange/v1/docs/api/websocket-single-page/
[public-instrument-catalog]: https://exchange-developer.crypto.com/exchange/v1/docs/api/rest-single-page/#public-get-instruments
