# Capture applications

| Exchange | Spot and perpetuals | Instrument and splitting tools |
| --- | --- | --- |
| Coinbase | [coinbase_md_capture][coinbase] | [Instruments][coinbase-instruments] · [Symbol splitter][coinbase-splitter] |
| Crypto.com | [crypto_com_md_capture][crypto-com] | [Instruments][crypto-com-instruments] · [Symbol splitter][crypto-com-splitter] |
| Deribit | [deribit_md_capture][deribit] | [Instruments][deribit-instruments] · [Symbol splitter][deribit-splitter] |
| HTX | [htx_md_capture][htx] | [Instruments][htx-instruments] · [Symbol splitter][htx-splitter] |
| OKX | [okx_md_capture][okx] | [Instruments][okx-instruments] · [Spot symbol splitter][okx-splitter] |

Each app defines its top-level configuration, assembly and relay in `main.cpp`. Its `md_subscriber_config.h` defines and validates the connection and subscription config. Its `md_subscriber.h` implements the exchange’s subscription and heartbeat protocol. The apps use the application lifecycle, Asio service and asynchronous MD sink. Connection and storage failures stop the process. Ctrl-C drains the writer and closes the session index.

## Configuration and output

The generated `spot` and `perp` profiles specify a WebSocket URL, BTC and ETH instruments, and distinct log and data destinations. To use another access point, edit `md_subscriber.connection.endpoint` in the profile or override it for one run. From the build directory, preview the effective configuration with

```sh
bin/coinbase_md_capture --config genconfig/spot/coinbase_md_capture.json \
    --set /md_subscriber/connection/endpoint=wss://feed.example.org/ws --check-config=view
```

Coinbase, Crypto.com, Deribit and HTX require an explicit `wss://` endpoint. Their `md_subscriber.market` field identifies the market for subscription rules and session splitting. Coinbase also uses it to choose between the spot and perpetual wire protocols. Select any of `ticker`, `trade` and `depth` in `md_subscriber.subscription.channels`. The guides above list the corresponding wire channels. OKX uses its native channel names.

Run from `build/release` for paths relative to that directory. Each session contains the effective configuration in `meta/config.json`, UTC-hour segments, and `meta/index.json`. Each record contains the receive time in Unix microseconds, a space, the exchange JSON, and a newline. The capture also retains received JSON acknowledgements and application heartbeats. Use `tools/md_capture/read_capture.py` from the repository root to inspect an hourly file.

## Split a completed session

Pass the session directory to the exchange's symbol splitter. It replaces the original hourly files with per-symbol files, updates the index and preserves raw record bytes, receive order and compression. Records carrying a symbol go to that instrument. Session-wide messages go to every configured symbol. Index entries count the full uncompressed record bytes. Rerunning the splitter resumes an interrupted publication or leaves a completed split intact.

See the [capture reference design][capture-design] for the storage and replay contracts.

[coinbase]: coinbase/coinbase_md_capture/README.md
[coinbase-instruments]: coinbase/coinbase_instruments.py
[coinbase-splitter]: coinbase/coinbase_symbol_splitter.py
[crypto-com]: crypto_com/crypto_com_md_capture/README.md
[crypto-com-instruments]: crypto_com/crypto_com_instruments.py
[crypto-com-splitter]: crypto_com/crypto_com_symbol_splitter.py
[deribit]: deribit/deribit_md_capture/README.md
[deribit-instruments]: deribit/deribit_instruments.py
[deribit-splitter]: deribit/deribit_symbol_splitter.py
[htx]: htx/htx_md_capture/README.md
[htx-instruments]: htx/htx_instruments.py
[htx-splitter]: htx/htx_symbol_splitter.py
[okx]: okx/okx_md_capture/README.md
[okx-instruments]: okx/okx_instruments.py
[okx-splitter]: okx/okx_symbol_splitter.py
[capture-design]: ../docs/md_capture/md_capture_reference_design.md
