# Market-data capture documentation

The design documents cover implemented behavior, agreed direction and open proposals.
They describe responsibilities and data contracts independently of module placement.

| Read first | Document | Purpose |
| --- | --- | --- |
| 1 | [MD capture reference design][capture-design] | Capture structure, rationale and current limitations |
| 2 | [Backend processing][backend-processing] | Independent services, hot-hot redundancy and reconciliation |
| 3 | [MD session storage][md-session-storage] | Shared session folders and metadata used by the [OKX capture policy][md-capture-policy] |
| 4 | [Market data services][md-services] | Raw and derived datasets, symbol history, retention and delivery |

- [Project overview][repo]: purpose, key components, dependencies, build and license.
- [Development and CI][development]: hosted build checks and the Docker development environment.
- The [MD logger guide][logger] covers text recording, configuration and failure handling.
- The [binary capture guide](binary_capture.md) describes the record layout and reader for MEXC spot and Binance spot SBE.
- The `app` repository documents the lifecycle state machine, events, signals and transitions in its [application control guide][app-control].
- [Applications][apps]: current capture applications and their operating guides.
- [Application-layer plan][application-layer-plan]: platform architecture and ownership boundaries.
- [Shared build documentation][kit]: build instructions, conventions and recipes.
- [Repository instructions][agents]: agent guidance.

[capture-design]: md_capture_reference_design.md
[backend-processing]: backend_processing.md
[md-session-storage]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_session_store.md
[md-capture-policy]: ../../apps/okx/okx_md_capture/md_capture_policy.md
[md-services]: md_services.md
[repo]: ../../README.md
[development]: development.md
[logger]: https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_logger.md
[app-control]: https://github.com/nomisma-labs/app/blob/v0.1.0/docs/app/app_control.md
[apps]: ../../apps/README.md
[application-layer-plan]: https://github.com/nomisma-labs/handbook/blob/master/master-plan/application-layer.md
[kit]: ../kit/README.md
[agents]: ../../AGENTS.md
