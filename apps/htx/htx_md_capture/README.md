# HTX market-data capture

`htx_md_capture` captures one HTX market per process. Run both configurations in separate processes to capture spot and perpetuals concurrently.

| Market | Example symbols | WebSocket endpoint | Ticker, trade and depth channels |
| --- | --- | --- | --- |
| `htx_spot` | `btcusdt`, `ethusdt` | `wss://api.huobi.pro/ws` | `bbo`, `trade.detail`, `depth.step0` |
| `htx_perp` | `BTC-USDT`, `ETH-USDT` | `wss://api.hbdm.com/linear-swap-ws` | `bbo`, `trade.detail`, `depth.step0` |

The perpetual config selects the linear swap market. The client sends one request per symbol/channel pair, 200 ms apart, with a limit of 100 pairs. It decompresses each gzip message before storing the JSON and echoes incoming `ping` values in `pong` replies. Decoded frames are limited to 16 MiB.

Set `md_subscriber.connection.endpoint` to the full `wss://` URL. The [standalone config][config] supplies the spot URL. The [perpetual profile][jcfg] sets its own URL.

## Run

Build from the repository root with `cmake --preset release` and `cmake --build --preset release`. From `build/release`, run either generated configuration.

```sh
bin/htx_md_capture --config genconfig/spot/htx_md_capture.json
bin/htx_md_capture --config genconfig/perp/htx_md_capture.json
```

Each example runs for 600 seconds and writes an indexed gzip session under `data/htx-spot-*` or `data/htx-perp-*`. Use `--check-config` to inspect a profile.

## Discover and split

From the repository root, run the instrument tool with `spot` or `perp`. It writes `spot.json` or `perp.json` in the current directory. Pass the completed session directory to the splitter.

```sh
python3 apps/htx/htx_instruments.py spot
python3 apps/htx/htx_symbol_splitter.py "$session"
```

Spot instrument IDs are in `data[].sc`. The perpetual tool selects `business_type=swap` and uses `data[].contract_code`. The splitter reads `market.<symbol>.<feed>` from `ch` on updates and `subbed` on acknowledgements. Filenames use lowercase spot symbols and uppercase perpetual contract codes. The [capture applications guide][apps] describes session-wide records, file replacement, and replay.

[HTX spot API][htx-spot-api] and [linear swaps API][linear-swaps-api].

[jcfg]: config/htx_md_capture_jcfg.json
[config]: config/htx_md_capture.json
[apps]: ../../README.md
[htx-spot-api]: https://huobiapi.github.io/docs/spot/v1/en/#websocket-market-data
[linear-swaps-api]: https://huobiapi.github.io/docs/usdt_swap/v1/en/
