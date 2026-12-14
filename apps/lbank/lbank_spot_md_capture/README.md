# LBank spot market-data capture

`lbank_spot_md_capture` subscribes to the LBank V2 public socket. The [configuration][config] sets `md_subscriber.market` to `lbank_spot` and `md_subscriber.connection.endpoint` to `wss://api.lbank.info/ws/V2/`. Change the URL in that field to use a different access point.

The subscriber lowercases pairs such as `btc_usdt`. The `ticker`, `trade` and `depth` channels request `tick`, `trade` and 100 levels of `depth`. The app allows up to 100 symbol/channel pairs and spaces requests 200 ms apart. It replies to each server ping with a JSON pong carrying the server's token. Incoming messages are limited to 16 MiB by default through `md_subscriber.connection.max_message_size`.

Run the generated profile from `build/release`. Add `--check-config` to validate it offline.

```sh
bin/lbank_spot_md_capture --config genconfig/spot/lbank_spot_md_capture.json
```

The example captures `btc_usdt` and `eth_usdt` for 600 seconds in an indexed gzip session under `data/lbank-spot-*`. Use [LBank perpetual capture][perp] for linear contracts.

[config]: config/lbank_spot_md_capture.json
[perp]: ../lbank_perp_md_capture/README.md
