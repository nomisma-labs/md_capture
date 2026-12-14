# Binary capture files

[MEXC spot][mexc] and [Binance spot SBE][binance] use `nom::bin_md_sink` and `nom::bin_md_logger`. Each record contains one complete incoming WebSocket application message after transport reassembly and decompression. The logger preserves every byte, including NUL, space, CR and LF. JSON acknowledgements, errors and application heartbeats share the stream with market messages in receive order. WebSocket opcodes and control frames are outside this format.

## NMD1 records

An hourly file contains consecutive records. After optional gzip decompression, read the following 16-byte header and then exactly the indicated number of payload bytes. Both integers use little-endian byte order.

| Offset | Size | Meaning |
| --- | --- | --- |
| 0 | 4 | ASCII `NMD1` identifies the record format and version |
| 4 | 8 | Signed Unix microseconds at receive time |
| 12 | 4 | Unsigned payload size in bytes |
| 16 | Variable | Original payload |

There is no delimiter, alignment padding or file header. The next record starts immediately after the payload. A payload can itself contain `NMD1`, so searching for the magic bytes cannot establish a record boundary.

## Storage and inspection

The existing `md_sink.md_logger` config controls batching, UTC-hour file rotation, paths and gzip. The binary examples set `store.datafile_prefix` to `bin`. Each entry in `meta/index.json` counts complete records and includes the 16-byte headers in its uncompressed byte count. Use `meta/config.json` to identify the market and subscription.

From the repository root, inspect a file using the [binary reader][reader]. The command prints JSON lines containing the file name, receive timestamp and a base64 representation of each payload.

```sh
python3 tools/md_capture/read_bin_capture.py build/release/data/mexc-spot-*/bin-*.dat.gz
```

For direct processing, `read_records(path)` yields `(received_us, payload_bytes)`. The reader rejects unknown versions, truncated records and payloads over 256 MiB. With `--recover` it reports the first invalid byte offset and returns the complete record prefix. The original file stays unchanged.

[mexc]: ../../apps/mexc/mexc_spot_md_capture/README.md
[binance]: ../../apps/binance/binance_spot_sbe_md_capture/README.md
[reader]: ../../tools/md_capture/read_bin_capture.py
