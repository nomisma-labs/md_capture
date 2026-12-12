# Changelog

Notable changes to this repo. The format follows [Keep a Changelog][format],
and versions follow [Semantic Versioning][semver]; how to release:
[docs/kit/build.md][versioning].

## [Unreleased]

## [0.6.2] - 2026-12-13

- Add capture applications, instrument catalogs and symbol splitters for Coinbase, Crypto.com,
  Deribit and HTX. Add OKX instrument discovery and dedicated spot and perpetual configurations.
- Move Markdown link definitions to the end of each document and sync the shared kit from
  `cmake_template` v0.14.3.
- Pin `md` v0.1.4 for the capture sink, logger and session store. The `nom.services` module and
  `nom::services` target have been removed. Consumers use `find_package(md CONFIG REQUIRED)`,
  link `nom::md` and import `nom.md`.
- Use `app` v0.1.4 for application lifecycle events, `app_control` and `config_owner` via
  `nom.app`. The `md` dependency supplies this release and `asio_comm` v0.11.4.
- Use the GCC 16 diagnostic macros from the shared `base/util/compiler_workarounds.h` header.

## [0.6.1] - 2026-12-03

- Pin `asio_comm` v0.10.3 and require `nom_core` v0.7.2 for installed consumers. The capture design identifies the shared runtime code as component-layer code.
- Store the effective capture configuration and hourly file index under `meta/`. This removes the `metafile` configuration field and the `md_session_store::metafile()` and `datafile()` accessors.
- Add an offline tool to split a completed OKX capture session by symbol.

## [0.6.0] - 2026-12-03

- Write capture records to one session folder per run, with forward-only UTC hourly rollover and optional gzip. Configure the destination with `md_sink.md_logger.store.folder_prefix`.
- Pin `asio_comm` v0.10.1 with shared fatal timer diagnostics.

## [0.5.1] - 2026-12-02

- Use `nom::clock::time_point` directly for market-data receive times and pin `asio_comm` v0.10.0.

## [0.5.0] - 2026-12-02

- Record WebSocket receive time in Unix microseconds using the platform clock from `asio_comm` v0.9.0.
- Add `md_session_store` for unique UTC session folders and hourly plain or gzip files.

## [0.4.0] - 2026-12-02

- Migrate the OKX operational log setting to `log.file.path` and pin `asio_comm` v0.8.0.

## [0.3.1] - 2026-12-02

- Pin `asio_comm` v0.7.1 and `nom_core` v0.4.1 to use the path mapping from `json_config`.

## [0.3.0] - 2026-12-02

- Write the WebSocket receive timestamp in steady-clock microseconds to each OKX market-data record.
- Pin `asio_comm` v0.7.0 and use the shared path and file-stream utilities through `nom_core` v0.4.0.

## [0.2.0] - 2026-11-24

- Support CMake 4.5 native `import std` and retain CMake 4.4 support through cmake_template v0.14.1.
- Update dependency pins to asio_comm v0.6.2.

- GitHub CI is enabled for build, test and quality checks. A Docker toolchain helper follows
  the latest CI image, with container build outputs separated from native builds.
- Shared application nodes, lifecycle events, `md_logger` and `md_sink` are available through
  `nom.services` / `nom::services`.
- GCC 16 Debug builds share Asio declarations between service partitions to avoid duplicate
  `query`, `require` and `prefer` symbols.

## [0.1.0] - 2026-11-12

Initial release.

### Included

- `okx_md_capture`: OKX Spot capture for configurable symbols and `tickers`, `trades` and
  `books` channels, with JSON config, operational logging and application heartbeat checks.
- Assembly-based application control with graceful shutdown, runtime limits, periodic health
  checks and console signals for stopping capture or flushing the operational log.
- `nom.md_logger`: buffered capture through one writer thread into one configured append-only
  file, with batching, write retries, counters and final-write error reporting. Records contain
  a local receive timestamp in microseconds followed by the received JSON; symbols and channels
  share the same file, without rotation or metadata sidecars.
- Text capture reader with valid-prefix recovery, logger and application-control unit tests,
  config validation tests and a local TLS capture integration test.
- Reference and design documentation for capture, backend processing and market-data services.
- C++23 modules and the `cmake_template v0.14.0` build kit. The sole direct repository dependency
  is `asio_comm v0.6.1`, which supplies `nom.core` through `nom_core v0.3.1`.
- Sustainable Use License 1.0 for project-owned code and documentation; the shared build kit
  and declared MIT exceptions retain their MIT notices. Installed artifacts include the license.

[format]: https://keepachangelog.com/en/1.1.0/
[semver]: https://semver.org
[versioning]: docs/kit/build.md#versioning
