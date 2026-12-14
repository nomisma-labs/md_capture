# LBank perpetual market-data capture

`lbank_perp_md_capture` subscribes to the public `linear` channel. The [configuration][config] sets `md_subscriber.market` to `lbank_perp` and `md_subscriber.connection.endpoint` to `wss://openapi.lbank.com/wss/openapi/public`. Change the URL in that field to use a different access point.

The subscriber uppercases symbols such as `BTCUSDT`. The `ticker`, `trade` and `depth` channels request `tick`, `trade` and 25 levels of `depth`. Each request carries an ID and a timestamp in Unix milliseconds. The app allows up to 100 symbol/channel pairs and spaces requests 200 ms apart.

Under `md_subscriber.connection`, `heartbeat_sec` controls how often the app sends a timestamped JSON ping (default 15 seconds). The subscriber also answers server-initiated JSON pings with a pong that echoes the server's timestamp. The incoming message limit `max_message_size` defaults to 16 MiB.

Run the generated profile from `build/release`. Add `--check-config` to validate it offline.

```sh
bin/lbank_perp_md_capture --config genconfig/perp/lbank_perp_md_capture.json
```

The example captures `BTCUSDT` and `ETHUSDT` for 600 seconds in an indexed gzip session under `data/lbank-perp-*`. Use [LBank spot capture][spot] for the V2 spot socket.

[config]: config/lbank_perp_md_capture.json
[spot]: ../lbank_spot_md_capture/README.md
