# Market-data capture policy

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

One capture run owns one session folder. The `nom::md_session_store` class in `nom.services` creates the folder
and writes hourly data files. Each exchange defines the record format and how its tools
process the session. OKX integration is planned.

## Store configuration

| Field | Type | Default | Meaning |
| --- | --- | --- | --- |
| `folder` | `cfg_path` | Required | Session folder prefix, including any parent directories. |
| `metafile` | `cfg_string` | `"manifest.json"` | Metadata filename inside the session folder. |
| `datafile` | `cfg_string` | `""` | Optional prefix for hourly data filenames. |
| `compression` | `cfg_bool` | `true` | Stream data through gzip and append `.gz`. |

`metafile` must be a nonempty filename. `datafile` accepts either an empty string or a single filename component. With
`{"folder": "data/okx-spot"}`, the first two hours of data could look like this.

```text
data/okx-spot-20261202-172235-123/
  20261202-17.dat.gz
  20261202-18.dat.gz
```

Both names use UTC. The folder suffix uses the session start at millisecond precision.
The store claims the directory atomically and advances only the candidate name by one
millisecond on collision.

Each record's receive timestamp in Unix microseconds determines its UTC hour, even when
the writer processes records from different hours together. Empty hours produce no files.
With `"datafile": "trades"` and `"compression": false`, the second file above is `trades-20261202-18.dat`.

Record each receive timestamp as observed, even when the clock moves
backward. If it crosses into an earlier hour, append the record to that hour's file. The feed
validator will normalize backward timestamps in its output and preserve the raw capture.

## Session metadata and processing

The planned manifest is the tools' index of the session. It records the session times and, for
each logical data stream, its symbols, channels, roll mask and ordered physical files. The
store exposes the configured manifest path. Human-readable metadata belongs under `meta/`.
Processing tools can add split streams or validation results and update the manifest.

See the [OKX capture policy](../../apps/okx/okx_md_capture/md_capture_policy.md).
