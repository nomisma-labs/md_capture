# Coinbase market-data capture

`coinbase_md_capture` captures one Coinbase market per process. Run both configurations in separate processes to capture spot and perpetuals concurrently.

| Market | Example symbols | WebSocket endpoint | Ticker, trade and depth channels |
| --- | --- | --- | --- |
| `coinbase_spot` | `BTC-USD`, `ETH-USD` | `wss://ws-feed.exchange.coinbase.com` | `ticker`, `matches`, `level2_batch` |
| `coinbase_perp` | `BTC_USDC-PERPETUAL`, `ETH_USDC-PERPETUAL` | `wss://streams.drb.coinbase.com/ws/api/v2` | `ticker`, `trades`, `book` at 100 ms |

Spot also subscribes to the per-product heartbeat. The perpetual feed uses Deribit-compatible JSON-RPC. It checks that the exchange acknowledged every requested channel. The subscription limit is 100 configured symbol/channel pairs for spot and 500 for perpetuals.

Set `md_subscriber.connection.endpoint` to the full `wss://` URL. The [standalone config][config] supplies the spot URL. The [perpetual profile][jcfg] sets its own URL.

## Run

Build from the repository root with `cmake --preset release` and `cmake --build --preset release`. From `build/release`, run either generated configuration.

```sh
bin/coinbase_md_capture --config genconfig/spot/coinbase_md_capture.json
bin/coinbase_md_capture --config genconfig/perp/coinbase_md_capture.json
```

Each example runs for 600 seconds and writes an indexed gzip session under `data/coinbase-spot-*` or `data/coinbase-perp-*`. Use `--check-config` to inspect a profile.

## Discover and split

From the repository root, run the instrument tool with `spot` or `perp`. It writes `spot.json` or `perp.json` in the current directory. Pass the completed session directory to the splitter.

```sh
python3 apps/coinbase/coinbase_instruments.py spot
python3 apps/coinbase/coinbase_symbol_splitter.py "$session"
```

Spot writes the Exchange `/products` array, excluding delisted products. The perpetual catalog retains JSON-RPC `result` rows with `kind=future` and `settlement_period=perpetual`. Spot records carry `product_id`. Perpetual notifications carry the instrument in `params.channel`. The [capture applications guide][apps] describes session-wide records, file replacement, and replay.

[Coinbase Exchange channels][coinbase-exchange-channels] and [Exchange products][exchange-products].

[jcfg]: config/coinbase_md_capture_jcfg.json
[config]: config/coinbase_md_capture.json
[apps]: ../../README.md
[coinbase-exchange-channels]: https://docs.cdp.coinbase.com/exchange/websocket-feed/channels
[exchange-products]: https://docs.cdp.coinbase.com/api-reference/exchange-api/rest-api/products/get-all-known-trading-pairs
