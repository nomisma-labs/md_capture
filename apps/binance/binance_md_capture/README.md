# Binance JSON market-data capture

`binance_md_capture` records either spot or USDⓈ-M perpetual streams on one WebSocket. For spot SBE, use the [binary capture app](../binance_spot_sbe_md_capture/README.md). The [base configuration][config] supplies the spot URL. The [perpetual profile][profiles] overrides `md_subscriber.connection.endpoint` with the USDⓈ-M public route.

| Profile | Market | Example endpoint |
| --- | --- | --- |
| `spot` | `binance_spot` | `wss://stream.binance.com:443/ws` |
| `perp` | `binance_perp` | `wss://fstream.binance.com/public/ws` |

The subscriber sends one `SUBSCRIBE` request with up to 1,024 streams. It lowercases symbols such as `BTCUSDT` and maps `ticker`, `trade` and `depth` to `bookTicker`, `trade` and `depth@100ms`. The archive contains streaming depth differences. Reconstructing an order book requires a separate snapshot and synchronization step.

From `build/release`, choose one generated configuration.

```sh
bin/binance_md_capture --config genconfig/spot/binance_md_capture.json
bin/binance_md_capture --config genconfig/perp/binance_md_capture.json
```

The examples run for 600 seconds. Each writes an indexed gzip session under `data/binance-spot-*` or `data/binance-perp-*`. Add `--check-config` to validate a profile offline.

[config]: config/binance_md_capture.json
[profiles]: config/binance_md_capture_jcfg.json
