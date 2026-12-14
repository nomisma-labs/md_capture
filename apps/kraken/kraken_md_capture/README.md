# Kraken market-data capture

`kraken_md_capture` sends one v2 subscription per channel with the complete list of symbols. The [spot config](config/kraken_md_capture.json) and [perpetual profile](config/kraken_md_capture_jcfg.json) each supply a full WebSocket URL in `md_subscriber.connection.endpoint`.

| Market | Subscription |
| --- | --- |
| `kraken_spot` | Pairs such as `BTC/USD`. Ticker updates use `event_trigger=bbo`. |
| `kraken_perp` | Contracts prefixed with `PF_` or `PI_`, such as `PF_XBTUSD`. Each request specifies `asset_class=derivatives`. |

The app uppercases symbols and maps `ticker`, `trade` and `depth` to `ticker`, `trade` and `book`. It requests initial snapshots and sets book depth to 100. The app allows up to 100 symbol/channel pairs, spaces requests 200 ms apart and sends WebSocket control pings.

## Run

Build the `release` preset and run either command from `build/release`. Use separate processes to capture both markets concurrently.

```sh
bin/kraken_md_capture --config genconfig/spot/kraken_md_capture.json
bin/kraken_md_capture --config genconfig/perp/kraken_md_capture.json
```

Both examples run for 600 seconds and write indexed gzip sessions under `data/kraken-spot-*` and `data/kraken-perp-*`. Add `--check-config` to validate a profile offline.
