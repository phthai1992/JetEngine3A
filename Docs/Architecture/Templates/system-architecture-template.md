# <System or Subsystem Name>

## Document metadata

- Status: Proposed | Accepted | Superseded | Deprecated
- Maturity: Concept | Initial | Implemented | Stable
- Scope: <repository, subsystem, or workflow>
- Owner: <team or person>
- Last reviewed: YYYY-MM-DD
- Related modules: <links>
- Related ADRs: <links>

## Summary

Describe the system in one paragraph, including the outcome it provides and its position in JetEngine.

## Context and problem

What problem does this system solve? What constraints or existing boundaries shape the solution?

## Goals

- <measurable architectural goal>
- <measurable architectural goal>

## Non-goals

- <behavior deliberately outside this system>
- <future concern intentionally deferred>

## System context

Describe upstream producers, downstream consumers, external dependencies, and operators.

```mermaid
flowchart LR
    Producer["Producer"] --> System["System"] --> Consumer["Consumer"]
```

State what each arrow means.

## Responsibilities and ownership

| Responsibility | Owner | Notes |
|---|---|---|
| <responsibility> | <module> | <boundary> |

Also state what this system must not own.

## Module decomposition

| Module | Public responsibility | Private implementation knowledge | Dependencies |
|---|---|---|---|
| <module> | <contract> | <hidden detail> | <allowed modules> |

## Public contracts

Describe stable concepts, inputs, outputs, errors, and compatibility promises. Avoid final function signatures until implementation requires them.

## Data model and ownership

Describe identifiers, mutable state, persistent state, caches, ownership transfer, and lifetime.

## Runtime lifecycle

Describe initialization, normal operation, reload/recovery, and shutdown.

```mermaid
sequenceDiagram
    participant Caller
    participant System
    Caller->>System: Initialize
    Caller->>System: Operate
    Caller->>System: Shutdown
```

## Threading and synchronization

Identify owning threads, thread-safe operations, queues, synchronization, and shutdown behavior. Write `Single-threaded by design` if no concurrency is intended.

## Failure handling

Describe validation, partial initialization, retry, fallback, cleanup, and externally visible errors.

## Performance and resource constraints

List frame-time, memory, I/O, latency, scalability, or platform constraints and how they will be measured.

## Security and trust boundaries

Describe untrusted inputs, path handling, script execution, network data, or plugin loading. Write `Not applicable` with a reason when appropriate.

## Observability

Describe logs, metrics, profiling markers, diagnostics, crash context, and validation tooling.

## Verification strategy

Cover unit, integration, content validation, platform, stress, and failure-path testing.

## Alternatives considered

| Alternative | Advantages | Rejected because |
|---|---|---|
| <alternative> | <benefits> | <trade-off> |

## Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| <risk> | <impact> | <mitigation> |

## Open questions

- [ ] <question> — Owner: <name/team>; resolve when: <criterion>

## Change history

| Date | Change | Author |
|---|---|---|
| YYYY-MM-DD | Initial document | <author> |
