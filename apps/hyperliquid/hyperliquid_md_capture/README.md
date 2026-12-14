# Hyperliquid market-data capture

`hyperliquid_md_capture` uses the same subscription protocol for [spot](config/hyperliquid_md_capture.json) and [perpetuals](config/hyperliquid_md_capture_jcfg.json). Each profile supplies a full WebSocket URL in `md_subscriber.connection.endpoint`. The app preserves the exact spelling of the configured coins.

| Market | Symbol convention |
| --- | --- |
| `hyperliquid_spot` | Use the pair name from the `spotMeta` universe. The example uses `@142` for UBTC/USDC and `@151` for UETH/USDC. Verify the token indexes against the current catalog before changing pairs. |
| `hyperliquid_perp` | Use the metadata coin name, such as `BTC` or `ETH`. |

`ticker`, `trade` and `depth` select `bbo`, `trades` and `l2Book` snapshots. The app sends one subscription per symbol/channel pair, spaced 200 ms apart, with a limit of 100 pairs. It sends an application ping every `md_subscriber.connection.heartbeat_sec` seconds, 20 by default.

## Run

Build the `release` preset and run either command from `build/release`. Use separate processes to capture both markets concurrently.

```sh
bin/hyperliquid_md_capture --config genconfig/spot/hyperliquid_md_capture.json
bin/hyperliquid_md_capture --config genconfig/perp/hyperliquid_md_capture.json
```

Both examples run for 600 seconds and write indexed gzip sessions under `data/hyperliquid-spot-*` and `data/hyperliquid-perp-*`. Add `--check-config` to validate a profile offline.
