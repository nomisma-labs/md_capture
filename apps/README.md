# Capture applications

- [OKX spot and perpetual futures capture](okx/okx_md_capture/README.md): JSON-configured WebSocket capture into a
  single asynchronous MD logger stream, with local TLS integration tests.

Applications live under `apps/<exchange>/<app>/`, each with its CMake target, README and
configuration. The capture subscriber sends raw messages to the logger.
Expected coverage is around 20 data sources, with further extension possible; the list above
shows the current capture implementation.

See the [MD capture reference design](../docs/md_capture/md_capture_reference_design.md), [project overview](../README.md)
and [app recipe](../docs/kit/howto.md#an-app).
