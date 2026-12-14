# XT market-data capture

`xt_md_capture` captures one market per process. Set `md_subscriber.connection.endpoint` in the [spot configuration][config] or the [perpetual profile][profiles] to change the WebSocket URL.

| Market | Example endpoint | Ticker, trade and depth topics |
| --- | --- | --- |
| `xt_spot` | `wss://stream.xt.com/public` | `ticker`, `trade`, `depth` snapshots with 20 levels |
| `xt_perp` | `wss://fstream.xt.com/ws/market` | `agg_ticker`, `trade`, `depth_update` increments at 100 ms |

The subscriber lowercases symbols such as `btc_usdt` and sends one request for up to 100 symbol/channel pairs. Both [spot][spot-wss] and [perpetual][perp-wss] sockets require `permessage-deflate` during the WebSocket upgrade. The archive contains the resulting JSON messages and excludes plain-text heartbeat replies.

Under `md_subscriber.connection`, `heartbeat_sec` controls how often the app sends a text ping (default 20 seconds). Set the interval below the [spot][spot-ping] timeout of 60 seconds or the [perpetual][perp-wss] timeout of 30 seconds. The incoming message limit `max_message_size` defaults to 16 MiB.

Run either generated profile from `build/release`. Add `--check-config` to validate it offline.

```sh
bin/xt_md_capture --config genconfig/spot/xt_md_capture.json
bin/xt_md_capture --config genconfig/perp/xt_md_capture.json
```

Both examples capture `btc_usdt` and `eth_usdt` for 600 seconds in indexed gzip sessions under `data/xt-spot-*` and `data/xt-perp-*`.

[config]: config/xt_md_capture.json
[profiles]: config/xt_md_capture_jcfg.json
[spot-wss]: https://doc.xt.com/docs/spot/WebSocket%20Public/wss-general
[perp-wss]: https://doc.xt.com/docs/futures/WebsocKetV2/General_WSS_information
[spot-ping]: https://doc.xt.com/docs/spot/WebSocket%20Public/Heartbeat
