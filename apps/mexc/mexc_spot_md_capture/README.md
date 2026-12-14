# MEXC spot market-data capture

`mexc_spot_md_capture` records [Protobuf market messages][protobuf] and JSON control replies in the [binary capture format][format]. Use [MEXC perpetual capture][perp] for the JSON contract feed.

The [spot config][config] specifies the full WebSocket URL in `md_subscriber.connection.endpoint`. The subscriber uppercases symbols and sends a single `SUBSCRIPTION` request for up to 30 symbol/channel pairs. For example, the BTC depth stream is `spot@public.aggre.depth.v3.api.pb@100ms@BTCUSDT`.

| Config channel | Stream |
| --- | --- |
| `ticker` | `bookTicker` |
| `trade` | `deals` |
| `depth` | `depth` |

The subscriber sends a JSON ping every `md_subscriber.connection.heartbeat_sec` seconds, 20 by default. The default incoming message limit is 16 MiB.

From `build/release`, run the generated BTCUSDT and ETHUSDT profile. Add `--check-config` to validate it offline.

```sh
bin/mexc_spot_md_capture --config genconfig/spot/mexc_spot_md_capture.json
```

The example runs for 600 seconds and stores indexed gzip files under `data/mexc-spot-*`.

[config]: config/mexc_spot_md_capture.json
[format]: ../../../docs/md_capture/binary_capture.md
[perp]: ../mexc_perp_md_capture/README.md
[protobuf]: https://github.com/mexcdevelop/websocket-proto/blob/main/PushDataV3ApiWrapper.proto
