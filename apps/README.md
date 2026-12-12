# Capture applications

| Exchange | Spot and perpetuals | Instrument and splitting tools |
| --- | --- | --- |
| Coinbase | [coinbase_md_capture](coinbase/coinbase_md_capture/README.md) | [Instruments](coinbase/coinbase_instruments.py) · [Symbol splitter](coinbase/coinbase_symbol_splitter.py) |
| Crypto.com | [crypto_com_md_capture](crypto_com/crypto_com_md_capture/README.md) | [Instruments](crypto_com/crypto_com_instruments.py) · [Symbol splitter](crypto_com/crypto_com_symbol_splitter.py) |
| Deribit | [deribit_md_capture](deribit/deribit_md_capture/README.md) | [Instruments](deribit/deribit_instruments.py) · [Symbol splitter](deribit/deribit_symbol_splitter.py) |
| HTX | [htx_md_capture](htx/htx_md_capture/README.md) | [Instruments](htx/htx_instruments.py) · [Symbol splitter](htx/htx_symbol_splitter.py) |
| OKX | [okx_md_capture](okx/okx_md_capture/README.md) | [Instruments](okx/okx_instruments.py) · [Spot symbol splitter](okx/okx_symbol_splitter.py) |

Each executable uses the application lifecycle, Asio service and asynchronous MD sink. A run captures one configured market in receive order. Connection and storage failures stop the process. Ctrl-C drains the writer and closes the session index.

## Configuration and output

For Coinbase, Crypto.com, Deribit and HTX, the generated `spot` and `perp` profiles select the market, BTC and ETH instruments, and distinct log and data destinations. `md_subscriber.market` selects the endpoint and wire protocol. Set `md_subscriber.connection.endpoint` to override the URL. Select any of `ticker`, `trade` and `depth` in `md_subscriber.subscription.channels`. The guides above list the corresponding wire channels. OKX uses its native channel names.

Run from `build/release` for paths relative to that directory. Each session contains the effective configuration in `meta/config.json`, UTC-hour segments, and `meta/index.json`. Each record contains the receive time in Unix microseconds, a space, the exchange JSON, and a newline. The capture also retains received JSON acknowledgements and application heartbeats. Use `tools/md_capture/read_capture.py` from the repository root to inspect an hourly file.

## Split a completed session

Pass the session directory to the exchange's symbol splitter. It replaces the original hourly files with per-symbol files, updates the index and preserves raw record bytes, receive order and compression. Records carrying a symbol go to that instrument. Session-wide messages go to every configured symbol. Index entries count the full uncompressed record bytes. Rerunning the splitter resumes an interrupted publication or leaves a completed split intact.

See the [capture reference design](../docs/md_capture/md_capture_reference_design.md) for the storage and replay contracts.
