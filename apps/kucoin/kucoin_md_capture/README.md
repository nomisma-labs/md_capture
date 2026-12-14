# KuCoin market-data capture

`kucoin_md_capture` uses the public V2 WebSocket API. The [spot config](config/kucoin_md_capture.json) and [perpetual profile](config/kucoin_md_capture_jcfg.json) supply distinct WebSocket URLs in `md_subscriber.connection.endpoint`. Select `kucoin_spot` for `tradeType=SPOT` or `kucoin_perp` for `tradeType=FUTURES`. The app uppercases symbols before subscription.

| Config channel | Wire subscription |
| --- | --- |
| `ticker` | `ticker` for trade-driven updates plus `obu` depth 1 for best quotes |
| `trade` | `trade` |
| `depth` | `obu` depth 50 snapshots |

The app allows 100 configured symbol/channel pairs and spaces requests 200 ms apart. Set `md_subscriber.connection.heartbeat_sec` below the server’s advertised ping interval. The examples send an application ping every 15 seconds.

## Run

Build the `release` preset and run either command from `build/release`. Use separate processes to capture both markets concurrently.

```sh
bin/kucoin_md_capture --config genconfig/spot/kucoin_md_capture.json
bin/kucoin_md_capture --config genconfig/perp/kucoin_md_capture.json
```

Both examples run for 600 seconds and write indexed gzip sessions under `data/kucoin-spot-*` and `data/kucoin-perp-*`. Add `--check-config` to validate a profile offline.
