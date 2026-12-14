# Gate market-data capture

`gate_md_capture` records spot or USDT perpetual streams on one WebSocket. Set `md_subscriber.connection.endpoint` in the [base configuration][config] or the [perpetual profile][profiles] to change the URL.

| Market | Example endpoint | Ticker, trade and depth channels |
| --- | --- | --- |
| `gate_spot` | `wss://api.gateio.ws/ws/v4/` | `spot.book_ticker`, `spot.trades`, `spot.order_book` |
| `gate_perp` | `wss://fx-ws.gateio.ws/v4/ws/usdt` | `futures.book_ticker`, `futures.trades`, `futures.order_book_update` |

The subscriber uppercases symbols such as `BTC_USDT` and allows 100 symbol/channel pairs. Each ticker or trade request covers all symbols. The subscriber requests depth for each symbol individually, selecting 20 levels at 100 ms. Spot supplies snapshots and perpetuals supply incremental updates. The subscriber spaces requests 200 ms apart. The incoming message limit `md_subscriber.connection.max_message_size` defaults to 16 MiB.

From `build/release`, choose one generated configuration.

```sh
bin/gate_md_capture --config genconfig/spot/gate_md_capture.json
bin/gate_md_capture --config genconfig/perp/gate_md_capture.json
```

The examples run for 600 seconds. Each writes an indexed gzip session under `data/gate-spot-*` or `data/gate-perp-*`. Add `--check-config` to validate a profile offline.

[config]: config/gate_md_capture.json
[profiles]: config/gate_md_capture_jcfg.json
