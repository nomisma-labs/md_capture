# Market-data capture policy

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

One capture run owns one session folder. The `nom::md_session_store` class in `nom.services` creates the folder
and writes hourly data files. Each exchange defines the record format and how its tools
process the session.

## Store configuration

| Field | Type | Default | Meaning |
| --- | --- | --- | --- |
| `folder_prefix` | `cfg_path` | Required | Session folder prefix, including any parent directories. |
| `datafile_prefix` | `cfg_string` | `""` | Optional prefix for hourly data filenames. |
| `compression` | `cfg_bool` | `true` | Stream data through gzip and append `.gz`. |

`datafile_prefix` accepts either an empty string or a single filename component. With
`{"folder_prefix": "data/okx-spot"}`, the first two hours of data could look like this.

```text
data/okx-spot-20261202-172235-123/
  meta/
    config.json
    index.json
  20261202-17.dat.gz
  20261202-18.dat.gz
```

The session folder and hourly filenames use UTC. The folder suffix uses the session start at millisecond precision.
The store claims the directory atomically and advances only the candidate name by one
millisecond on collision. If all 100 candidate names are occupied, store construction throws
`std::filesystem::filesystem_error`.

The first record opens the file for its UTC receive hour. Batch flushes keep that stream
open. A record from a later UTC hour closes the active file and opens the next one, even
within a batch. Closed files are final. Skipped hours produce no files.
With `"datafile_prefix": "trades"` and `"compression": false`, the second file above is `trades-20261202-18.dat`.

If the clock moves backward, the writer appends to the active file and keeps the observed
timestamp. Reading the files in filename order and the records in line order reproduces
arrival order. The feed validator can normalize timestamps in its own output.

## Session metadata and processing

The session stores metadata under `meta/` and hourly data files at the session root.
Before starting the subscriber, `md_sink` saves the effective application configuration
in `meta/config.json`, including defaults and runtime overrides.

`meta/index.json` contains a single `files` array in write order. Each entry has a `path`
relative to the session folder. Its `first_record_at` and `last_record_at` are the receive
times of the first and last records in write order, in UTC with microsecond precision.

The store publishes an empty file list at startup. The first record adds a file with its
path and first timestamp. On rollover, one atomic replacement finalizes the previous entry
and adds the new one. The active entry's `last_record_at`, `record_count` and `size_bytes`
stay null until close. `size_bytes` counts all uncompressed record bytes, including each
timestamp, separating space and trailing newline. Ordinary batch flushes leave the index unchanged.

When the store is destroyed, it attempts to finalize the active entry even if the writer
failed. An abrupt process exit can leave that entry open. Once capture ends, a symbol splitter or feed
validator can update the directory with its outputs.

See the [OKX capture policy](../../apps/okx/okx_md_capture/md_capture_policy.md).
