# Binance spot SBE market-data capture

`binance_spot_sbe_md_capture` records [Binance spot SBE streams][sbe] and JSON replies in the [binary capture format][format]. The [JSON app][json] covers both public spot and USDⓈ-M perpetuals.

The [spot config][config] supplies the full WebSocket URL. The client sends the value of `BINANCE_SBE_API_KEY` in the `X-MBX-APIKEY` handshake header to **the configured endpoint**. Use a trusted endpoint. Supply the API key for an Ed25519 key pair through the process environment. The client needs no private key. The API key stays out of the config and its session copy.

The subscriber lowercases symbols and sends one JSON `SUBSCRIBE` request for up to 1,024 streams. The `ticker`, `trade` and `depth` channels select `bestBidAsk`, `trade` and incremental `depth`. Capture records the incoming stream without fetching a depth snapshot or reconstructing a book.

From `build/release`, check the profile offline without a key. Run the second command with the environment variable set.

```sh
bin/binance_spot_sbe_md_capture --config genconfig/spot/binance_spot_sbe_md_capture.json --check-config
bin/binance_spot_sbe_md_capture --config genconfig/spot/binance_spot_sbe_md_capture.json
```

The example captures BTCUSDT and ETHUSDT for 600 seconds under `data/binance-spot-sbe-*`.

[config]: config/binance_spot_sbe_md_capture.json
[format]: ../../../docs/md_capture/binary_capture.md
[json]: ../binance_md_capture/README.md
[sbe]: https://github.com/binance/binance-spot-api-docs/blob/master/sbe-market-data-streams.md
