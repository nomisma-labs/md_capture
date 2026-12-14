# Bybit market-data capture

`bybit_md_capture` subscribes to the V5 spot or linear public feed. Set `md_subscriber.connection.endpoint` in the [base configuration][config] or the [perpetual profile][profiles] to switch the WebSocket URL.

| Profile | Market | Example endpoint |
| --- | --- | --- |
| `spot` | `bybit_spot` | `wss://stream.bybit.com/v5/public/spot` |
| `perp` | `bybit_perp` | `wss://stream.bybit.com/v5/public/linear` |

The subscriber uppercases symbols and sends one request. It maps `ticker`, `trade` and `depth` to `tickers`, `publicTrade` and `orderbook.50`. Spot also selects `orderbook.1` for best quotes when `ticker` is enabled. This counts toward the ten-topic limit, so the default two symbols use eight topics. The linear profile allows up to 21,000 characters across all topic names.

The subscriber sends a JSON ping every `md_subscriber.connection.heartbeat_sec` seconds (default 20). The archive includes JSON acknowledgements and heartbeat replies. The incoming message limit `md_subscriber.connection.max_message_size` defaults to 16 MiB.

From `build/release`, choose one generated configuration.

```sh
bin/bybit_md_capture --config genconfig/spot/bybit_md_capture.json
bin/bybit_md_capture --config genconfig/perp/bybit_md_capture.json
```

The examples run for 600 seconds. Each writes an indexed gzip session under `data/bybit-spot-*` or `data/bybit-perp-*`. Add `--check-config` to validate a profile offline.

[config]: config/bybit_md_capture.json
[profiles]: config/bybit_md_capture_jcfg.json
