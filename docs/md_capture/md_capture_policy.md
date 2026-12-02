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
| `metafile` | `cfg_string` | `"manifest.json"` | Metadata filename inside the session folder. |
| `datafile_prefix` | `cfg_string` | `""` | Optional prefix for hourly data filenames. |
| `compression` | `cfg_bool` | `true` | Stream data through gzip and append `.gz`. |

`metafile` must be a nonempty filename. `datafile_prefix` accepts either an empty string or a single filename component. With
`{"folder_prefix": "data/okx-spot"}`, the first two hours of data could look like this.

```text
data/okx-spot-20261202-172235-123/
  20261202-17.dat.gz
  20261202-18.dat.gz
```

Both names use UTC. The folder suffix uses the session start at millisecond precision.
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

The planned manifest is the tools' index of the session. It records the session times and, for
each logical data stream, its symbols, channels, roll mask and ordered physical files. The
store exposes the configured manifest path. Human-readable metadata belongs under `meta/`.
Processing tools can add split streams or validation results and update the manifest.

See the [OKX capture policy](../../apps/okx/okx_md_capture/md_capture_policy.md).
