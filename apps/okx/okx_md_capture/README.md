# OKX market-data capture

`okx_md_capture` captures OKX spot and perpetual futures raw market data.

It is the current implementation described by the [MD capture reference design][capture-design].

## Build and run

### Manual build and run

From the repository root:

```bash
cmake --workflow --preset dev
build/dev/bin/okx_md_capture --config build/dev/genconfig/spot/okx_md_capture.json --check-config
build/dev/bin/okx_md_capture --config build/dev/genconfig/perp/okx_md_capture.json \
    --set /app_control/exit_after_sec=10
```

The `dev` build copies the standalone config to `build/dev/config/okx_md_capture/okx_md_capture.json`.
The [`spot` and `perp` sections][jcfg] inherit from that config and define their own symbols.

## Configuration

The [sample config][config] follows this hierarchy:

```text
app_config
├── log
├── md_subscriber
│   ├── connection
│   │   ├── endpoint
│   │   └── heartbeat_sec
│   └── subscription
│       ├── symbols
│       └── channels
├── md_sink
│   └── md_logger
│       ├── store (folder_prefix, datafile_prefix, compression)
│       ├── flush_records
│       └── flush_ms
└── app_control
    ├── exit_after_sec
    └── health_check_period_msec
```

`md_subscriber.subscription.symbols` and `md_sink.md_logger.store.folder_prefix` are required.
The tables below show the defaults for the remaining config params.
For configuration discovery, command-line overrides, validation and generation, see the
[json_config introduction][json-config-introduction].

`app_config::validate()` checks each component's config. `config_owner` enforces this validation
before constructing the assembly nodes, including when the assembly is created directly.
`--check-config` performs application-level config validation.

`log` configures operational logging using the shared
[logging configuration][logging-configuration].
Market-data output is configured separately under `md_sink.md_logger`.

### md_subscriber config

`connection` selects the source endpoint and heartbeat timing; `subscription` selects the
instruments and channels to capture. Param names below are relative to `md_subscriber`.

| Param | Default | Meaning and constraints |
| --- | --- | --- |
| `connection.endpoint` | `wss://ws.okx.com/ws/v5/public` | WebSocket endpoint; must use `wss://`. |
| `connection.heartbeat_sec` | `20` | Receive-silence period and heartbeat-response timeout, in seconds; 1..29. |
| `subscription.symbols` | Required | Nonempty list of nonempty OKX instrument IDs. The app subscribes in uppercase and rejects duplicates after normalization. OKX validates each ID. |
| `subscription.channels` | `["tickers","trades","books"]` | Nonempty subset of `tickers`, `trades` and `books`, without duplicates. |

### md_sink config

The OKX application reads the sink configuration from `md_sink.md_logger`. Set
`store.folder_prefix` to the capture destination. Relative paths resolve from the process
working directory. See [store configuration][store-configuration] for filenames
and compression, and [logger configuration][logger-configuration] for batching settings.

### app_control config

`app_control.exit_after_sec` limits the whole capture run, including connection setup.
`app_control.health_check_period_msec` sets how often the sink checks for writer failures during
feed silence. See the [application control guide][app-control] for defaults and accepted ranges.

## Market data output

Each run creates a fresh session folder. Its `meta/index.json` lists the hourly files and each closed
file's timestamps, record count and uncompressed size in bytes. The [OKX capture policy][md-capture-policy]
describes the layout.

Each record is `<timestamp-microseconds><space><JSON-object><LF>`. The timestamp is the WebSocket's
receive time in Unix microseconds. Literal CR/LF bytes in a message become
spaces; other bytes and JSON escapes remain unchanged. Subscription acknowledgements and
exchange error responses are recorded alongside market-data messages.

The default output is gzip. To inspect a session from the repository root, pass its hourly
files to the reader, for example:

```bash
python3 tools/md_capture/read_capture.py data/okx-spot-20261202-172235-123/*.dat.gz
```

To replace a completed spot session's hourly files with per-symbol files, follow the
[symbol splitter instructions][split-session].

See the [MD logger guide][md-logger-guide] for batching and shutdown.

## App lifecycle

Startup validates the configuration, initializes operational logging and starts the subscriber.
Connection, transport and reported MD writer failures stop the application.

| Trigger | Behavior |
| --- | --- |
| Ctrl-\ (`SIGQUIT`) | Flush the operational log and continue capturing. The shortcut can be used repeatedly. |
| Ctrl-C (`SIGINT`), runtime limit, explicit stop or completion | Perform normal shutdown; exit 0 if shutdown succeeds. |
| `SIGTERM` | Perform normal shutdown with exit 1, by application convention. |
| Reported component failure | Stop with exit 1, including failures reported during shutdown. |

An operational-log flush leaves MD writer batching unchanged. During shutdown, the subscriber
closes the connection, then the sink drains accepted market data and joins the writer thread.
Remaining I/O callbacks drain before the process exits. A final-write failure changes the exit
status to 1; a recorded failure cannot be replaced by a successful result within the same run.
Startup errors also return exit 1.

Exit status reports application completion. Exchange JSON error messages are stored as received
and do not themselves change that status. See the [lifecycle state machine][lifecycle-state-machine].

## App assembly/relay

[main.cpp][main] connects the OKX subscriber to the [capture assembly][capture-app]. Delivery between nodes is synchronous on the
caller's thread. The sink copies received data into its private MD logger before returning.
File I/O runs on the logger's writer thread. The [OKX event-flow diagram][okx-event-flow] shows the request and response paths.

[capture-design]: ../../../docs/md_capture/md_capture_reference_design.md
[jcfg]: config/okx_md_capture_jcfg.json
[config]: config/okx_md_capture.json
[json-config-introduction]: https://github.com/nomisma-labs/json_config/blob/master/docs/json_config/intro.md
[logging-configuration]: https://github.com/nomisma-labs/nom_core/blob/master/docs/nom_core/README.md#logging-configuration
[store-configuration]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_session_store.md#store-configuration
[logger-configuration]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_logger.md#configuration
[app-control]: https://github.com/nomisma-labs/app/blob/v0.1.0/docs/app/app_control.md#events-and-signals
[md-capture-policy]: md_capture_policy.md
[split-session]: md_capture_policy.md#splitting-a-completed-session
[md-logger-guide]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_logger.md
[lifecycle-state-machine]: https://github.com/nomisma-labs/app/blob/v0.1.0/docs/app/app_control.md#app-control-state-machine
[main]: main.cpp
[capture-app]: ../../common/capture_app.h
[okx-event-flow]: https://github.com/nomisma-labs/app/blob/v0.1.0/docs/app/app_control.md#example-event-flow-in-okx-market-data-capture
