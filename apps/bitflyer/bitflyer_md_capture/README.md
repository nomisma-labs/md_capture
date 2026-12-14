# bitFlyer market-data capture

`bitflyer_md_capture` subscribes to public spot products over JSON-RPC. The [spot config](config/bitflyer_md_capture.json) selects `bitflyer_spot` and supplies the full WebSocket URL in `md_subscriber.connection.endpoint`. Each product code is uppercased before subscription.

| Config channel | Wire channels for `BTC_JPY` |
| --- | --- |
| `ticker` | `lightning_ticker_BTC_JPY` |
| `trade` | `lightning_executions_BTC_JPY` |
| `depth` | `lightning_board_snapshot_BTC_JPY` and `lightning_board_BTC_JPY` |

Each channel uses a separate request on the same connection. The app records snapshots and incremental updates in arrival order without reconciling the book. The client sends WebSocket control pings.

## Run

Build the `release` preset and run from `build/release`.

```sh
bin/bitflyer_md_capture --config genconfig/spot/bitflyer_md_capture.json
```

The example runs for 600 seconds and writes an indexed gzip session under `data/bitflyer-spot-*`. Add `--check-config` to validate the profile offline.
