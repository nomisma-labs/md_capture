# Upbit market-data capture

`upbit_md_capture` uses one public WebSocket connection for spot market data. The [spot config](config/upbit_md_capture.json) selects `upbit_spot`. Set `md_subscriber.connection.endpoint` to the regional WebSocket URL and choose the corresponding market codes. The example uses the Singapore endpoint and SGD pairs.

The app uppercases the codes and sends a single ticket containing all selected types. `ticker`, `trade` and `depth` map to `ticker`, `trade` and `orderbook` in the `DEFAULT` format. The app accepts up to 100 symbol/channel pairs and sends WebSocket control pings. The payload inside Upbit’s binary WebSocket frames is UTF-8 JSON, which the text logger stores directly.

## Run

Build the `release` preset and run from `build/release`.

```sh
bin/upbit_md_capture --config genconfig/spot/upbit_md_capture.json
```

The example runs for 600 seconds and writes an indexed gzip session under `data/upbit-spot-*`. Add `--check-config` to validate the profile offline.
