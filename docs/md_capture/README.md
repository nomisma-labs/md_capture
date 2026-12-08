# Market-data capture documentation

The design documents cover implemented behavior, agreed direction and open proposals.
They describe responsibilities and data contracts independently of module placement.

| Read first | Document | Purpose |
| --- | --- | --- |
| 1 | [MD capture reference design](md_capture_reference_design.md) | Capture structure, rationale and current limitations |
| 2 | [Backend processing](backend_processing.md) | Independent services, hot-hot redundancy and reconciliation |
| 3 | [MD session storage](https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_session_store.md) | Shared session folders and metadata used by the [OKX capture policy](../../apps/okx/okx_md_capture/md_capture_policy.md) |
| 4 | [Market data services](md_services.md) | Raw and derived datasets, symbol history, retention and delivery |

- [Project overview](../../README.md): purpose, key components, dependencies, build and license.
- [Development and CI](development.md): hosted build checks and the Docker development environment.
- [MD logger implementation guide](https://github.com/nomisma-labs/md/blob/v0.1.0/docs/md/md_logger.md): current API, configuration and failure handling.
- The `app` repository documents the lifecycle state machine, events, signals and transitions in its [application control guide](https://github.com/nomisma-labs/app/blob/v0.1.0/docs/app/app_control.md).
- [Applications](../../apps/README.md): current capture applications and their operating guides.
- [Application-layer plan](https://github.com/nomisma-labs/handbook/blob/master/master-plan/application-layer.md): platform architecture and ownership boundaries.
- [Shared build documentation](../kit/README.md): build instructions, conventions and recipes.
- [Repository instructions](../../AGENTS.md): agent guidance.
