# MD capture reference design

AI-generated : finish review

This document describes the OKX reference implementation. The [capture applications guide][apps] lists the exchanges that use its lifecycle and session format.

Please also see:
1. [MD session storage guide][session-store] for the session layout and index
2. [Backend processing][backend-processing] - clean raw data, separate symbols streams, combine data channels, normalize, reformat, fill in gaps
3. [Market data services][md-services] covers the customer-facing MD directory (by exchange, asset class, symbol, date, granularity, type) and data delivery method.

## Purpose and scope

Capture original market data updates from exchanges, with enough context to interpret it later. MD capture preserves
observations for replay, investigation and reproducible dataset construction. It does not split
symbols, normalize market events, reconstruct books or remove duplicates while recording.

The expected scope is around **20 different data sources**, with room for future extension. An exchange may provide differnet market data access points for differnet instrument types. Even protocols to deliver market data may differ so **20 different data sources** doesn't mean "20 different exchanges" for this reason.
The current reference application captures OKX spot and perpetual futures market data.

## Componnets and their responsibilities

| Role | Responsibility | Reason for the boundary |
| --- | --- | --- |
| MD subscriber | Maintain a subscription and deliver received messages with capture time | Exchange connection/session behavior belongs to the source adapter |
| Symbol provider | Obtain instrument definitions and their changes | Recorded prices and quantities need the relevant instrument context |
| MD logger | Own received payloads, buffer them and write one ordered source stream | Storage work should not require symbol interpretation on the receive path |

A source stream is one independently acquired subscription or request stream; one exchange
can supply several. One capture process may own several such streams and loggers. **Each source
stream has its own MD logger**; a multiplexed subscription remains one stream even when it
contains many symbols or channels.
A separately subscribed stream has its own logger. A connection session identifies a continuous
subscription; a file period is a storage boundary and does not start or end that session.

The [MD session storage guide][session-store] defines the session folder and index. Each exchange owns its data layout and processing. The
[OKX capture policy][md-capture-policy] describes the first
application of that policy. Requesters and symbol acquisition remain planned work.

## Current reference flow

```mermaid
flowchart LR
    X["OKX public WebSocket"] --> S["Subscriber: forward timestamp and payload"]
    S --> L["MD logger: buffer records"]
    L --> W["Session store"]
    W --> F["Hourly data files"]
    S -. "source failure" .-> O["Operational supervision"]
    L -. "storage status" .-> O
```

The receive path transfers owned data to the logger; filesystem work happens in the background.
The logger does not inspect payload fields to select a destination. Symbol partitioning,
validation, cleaning and normalization belong to independently scheduled backend services.
Operational diagnostics are separate from market-data records.

### Recorded observations

The text logger writes one record per line.

```text
<local-receive-timestamp-in-microseconds> <received-JSON-object><LF>
```

The WebSocket samples the platform system clock when the message read completes.
Each complete application message becomes one record. Literal
CR/LF bytes in the payload become spaces; existing JSON escapes, field order and number spelling
remain unchanged. This is not a byte-for-byte archive of multiline payloads or network frames.

The OKX adapter handles plain `pong` separately and records other received payloads, including
JSON subscription acknowledgements and error responses. Recording these does not mean the app
has validated subscription success. The logger trusts the adapter's textual input.

MEXC spot and Binance spot SBE use [length-prefixed binary records](binary_capture.md).
These preserve the complete application payload, including JSON control responses.

Within one logger, record order preserves the source's acceptance order. Independent sources
and collectors have no universal order; their observations must remain identifiable. A later
reconciled dataset defines its own ordering and provenance.

### Completion and failure

Acceptance means the logger owns a record in memory, not that storage has committed it.
Shutdown first stops the producer, then drains and joins its writer. The existing `stop()`
already performs finishing and reports recorded writer failure; `error()` provides the reason.
Destruction provides cleanup but is not a positive recording-success report.

The writer reports errors from opening, writing and flushing the hourly stream.
Future package completion must extend these guarantees across all participating loggers.

## Current limitations

| Area | Current reference and consequence |
| --- | --- |
| Packaging | Each run owns a session folder with an index of its hourly files in write order |
| Queueing | One serialized producer; unbounded backlog. Batching thresholds are not capacity limits |
| Idle pending data in the text logger | Contended records enter a pending buffer, transferred on a later successful enqueue or `stop()`; the flush period alone does not bound their residence time |
| Storage | The writer flushes each batch and finalizes the active hourly file on rollover or shutdown. Power-loss durability is unverified |
| Recovery | The text and binary readers can return the valid record prefix. Managed recovery, upload and package publication remain open |
| Protocol context | Only receive time and payload are recorded. WebSocket opcodes, FIX session context, requests, symbols and machine-readable lifecycle evidence need further design |
| Feed health | No complete readiness, automatic reconnect, gap-accounting or market-data freshness contract yet |
| Validation | Local storage and TLS tests exist; sustained production performance, crash behavior and target network-storage guarantees are unproven |

The [MD logger guide][md-logger-guide] describes the implementation API. It is separate from this
design so changes to configuration plumbing, runtime composition or component-layer placement do
not redefine the capture contract.

[apps]: ../../apps/README.md
[session-store]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_session_store.md
[backend-processing]: backend_processing.md
[md-services]: md_services.md
[md-capture-policy]: ../../apps/okx/okx_md_capture/md_capture_policy.md
[md-logger-guide]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_logger.md
