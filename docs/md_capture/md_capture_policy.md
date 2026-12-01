# Market-data capture policy

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

This is the planned on-disk layout for Nomisma capture applications. Each run creates a dedicated session
folder. Every exchange uses the same folder naming rule and launch metadata. Each exchange
application defines how it stores and processes the market data inside that folder.

```text
<capture root>/
  <exchange>-YYYYMMDD-HHMMSS-mmm/
    app.json                     # how the application was launched
    env.json                     # host and process environment
    <original config filename>   # effective configuration for this run
    ...                          # exchange data and files added by processing tools
```

## Folder creation

At startup, take the UTC run-start time to millisecond precision and create the directory
atomically. If the name already exists, advance the candidate timestamp by one millisecond
and retry. For example, a collision at `okx-20261201-235959-999` gives the next candidate
`okx-20261202-000000-000`. Report other creation errors. Each restart creates a fresh folder.
Record the actual start time in `app.json` even when the folder name advances.

## Common metadata

| File | Shared structure |
| --- | --- |
| `app.json` | `started_at` (UTC), `executable`, `arguments` (array), `working_directory`, `config_filename`, `version` (the exact Git tag for the build), and `git_commit`. For an untagged build, use `null` for `version`. |
| `env.json` | A `host` object for available host, OS, kernel, architecture, CPU, memory and container details, and an `environment` object for process environment variables. |
| Original config filename | Save the effective configuration after imports and command-line overrides under the input file's basename. Its contents follow the application's configuration schema. |

A separate `session.json` for observed subscription start, acknowledgements and termination
is under consideration. Its inclusion and fields are open.

## Market data

The exchange capture document specifies its data filenames, record format, partitioning,
compression and processing tools. After capture, tools can add files to the same session folder
and update existing files there. The exchange policy identifies which files each tool creates
or updates. Raw observations and launch metadata preserve what the application received and
how it ran. Derived data and validation findings can be regenerated as tools change.

See the [OKX capture policy](../../apps/okx/okx_md_capture/md_capture_policy.md) for an example.
