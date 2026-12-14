# Bitget market-data capture

`bitget_md_capture` records spot or USDT perpetual streams. Both [profiles][profiles] inherit `md_subscriber.connection.endpoint` from the [base configuration][config]. The example uses `wss://ws.bitget.com/v3/ws/public`.

| Profile | Market | Subscription `instType` |
| --- | --- | --- |
| `spot` | `bitget_spot` | `spot` |
| `perp` | `bitget_perp` | `usdt-futures` |

The subscriber uppercases symbols and maps `ticker`, `trade` and `depth` to `ticker`, `publicTrade` and `books`. The single request allows up to 100 symbol/channel pairs and a 4,096-byte JSON `args` array.

The subscriber sends plain-text `ping` every `md_subscriber.connection.heartbeat_sec` seconds (default 20). It excludes plain-text `pong` replies from the JSON archive. The incoming message limit `md_subscriber.connection.max_message_size` defaults to 16 MiB.

From `build/release`, choose one generated configuration.

```sh
bin/bitget_md_capture --config genconfig/spot/bitget_md_capture.json
bin/bitget_md_capture --config genconfig/perp/bitget_md_capture.json
```

The examples run for 600 seconds. Each writes an indexed gzip session under `data/bitget-spot-*` or `data/bitget-perp-*`. Add `--check-config` to validate a profile offline.

[config]: config/bitget_md_capture.json
[profiles]: config/bitget_md_capture_jcfg.json
