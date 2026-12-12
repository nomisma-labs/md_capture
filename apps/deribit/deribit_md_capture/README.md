# Deribit market-data capture

`deribit_md_capture` captures one Deribit market per process. Run both configurations in separate processes to capture spot and perpetuals concurrently.

| Market | Example symbols | WebSocket endpoint | Ticker, trade and depth channels |
| --- | --- | --- | --- |
| `deribit_spot` | `BTC_USDT`, `ETH_USDT` | `wss://www.deribit.com/ws/api/v2` | `ticker`, `trades`, `book` at 100 ms |
| `deribit_perp` | `BTC-PERPETUAL`, `ETH-PERPETUAL` | `wss://www.deribit.com/ws/api/v2` | `ticker`, `trades`, `book` at 100 ms |

The client sends one `public/subscribe` request for up to 500 symbol/channel pairs, verifies the acknowledged channels, and uses WebSocket Ping/Pong to check the connection.

Set `md_subscriber.connection.endpoint` to the full `wss://` URL. The spot and perpetual profiles inherit the same URL from the [standalone config][config].

## Run

Build from the repository root with `cmake --preset release` and `cmake --build --preset release`. From `build/release`, run either generated configuration.

```sh
bin/deribit_md_capture --config genconfig/spot/deribit_md_capture.json
bin/deribit_md_capture --config genconfig/perp/deribit_md_capture.json
```

Each example runs for 600 seconds and writes an indexed gzip session under `data/deribit-spot-*` or `data/deribit-perp-*`. Use `--check-config` to inspect a profile. The [profile definitions][jcfg] select the instruments and output paths.

## Discover and split

From the repository root, run the instrument tool with `spot` or `perp`. It writes `spot.json` or `perp.json` in the current directory. Pass the completed session directory to the splitter.

```sh
python3 apps/deribit/deribit_instruments.py spot
python3 apps/deribit/deribit_symbol_splitter.py "$session"
```

The instrument tool requests all currencies with `expired=false`. It retains `kind=spot` for spot and `kind=future` with `settlement_period=perpetual` for perpetuals. Notifications carry the instrument in `params.channel` for book and ticker objects and for batched trades. The [capture applications guide][apps] describes session-wide records, file replacement, and replay.

[Deribit public subscriptions][deribit-public-subscriptions] and [instrument catalog][instrument-catalog].

[jcfg]: config/deribit_md_capture_jcfg.json
[config]: config/deribit_md_capture.json
[apps]: ../../README.md
[deribit-public-subscriptions]: https://docs.deribit.com/api-reference/subscription-management/public-subscribe
[instrument-catalog]: https://docs.deribit.com/api-reference/market-data/public-get_instruments
