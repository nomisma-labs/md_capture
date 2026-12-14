# MEXC perpetual market-data capture

`mexc_perp_md_capture` requests uncompressed JSON from the MEXC contract socket. The [configuration][config] sets `md_subscriber.market` to `mexc_perp` and `md_subscriber.connection.endpoint` to `wss://contract.mexc.com/edge`. Change the URL in that field to use a different access point.

The subscriber uppercases symbols such as `BTC_USDT`. The `ticker`, `trade` and `depth` channels request `sub.ticker`, `sub.deal` and five-level `sub.depth.full` snapshots. The app allows up to 100 symbol/channel pairs and spaces requests 200 ms apart.

Under `md_subscriber.connection`, `heartbeat_sec` controls how often the app sends a JSON ping (default 15 seconds). The incoming message limit `max_message_size` defaults to 16 MiB.

Run the generated profile from `build/release`. Add `--check-config` to validate it offline.

```sh
bin/mexc_perp_md_capture --config genconfig/perp/mexc_perp_md_capture.json
```

The example captures `BTC_USDT` and `ETH_USDT` for 600 seconds in an indexed gzip session under `data/mexc-perp-*`. Use [MEXC spot capture][spot] for the Protobuf feed.

[config]: config/mexc_perp_md_capture.json
[spot]: ../mexc_spot_md_capture/README.md
